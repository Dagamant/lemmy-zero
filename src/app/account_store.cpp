/*
 * SPDX-License-Identifier: MIT
 *
 * File format:
 *
 *   active=<instance> <username>
 *   [account]
 *   instance=https://lemmy.world
 *   username=alice
 *   jwt=...
 *
 * The single-account format of 0.5 and earlier (instance/username/jwt with
 * no [account] line) is read as one active account.
 */

#include "account_store.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace app {
namespace {

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

} // namespace

bool Account::same_as(const Account& other) const {
    return instance_url == other.instance_url && lower(username) == lower(other.username);
}

AccountStore::Contents AccountStore::read() const {
    Contents contents;
    std::ifstream in(path_);
    if (!in) return contents;
    std::string active_key;
    bool legacy = true;
    Account current;
    bool have_current = false;
    auto flush = [&] {
        if (have_current && !current.instance_url.empty() && !current.jwt.empty()) {
            contents.accounts.push_back(current);
        }
        current = {};
        have_current = false;
    };
    std::string line;
    while (std::getline(in, line)) {
        if (line == "[account]") {
            legacy = false;
            flush();
            have_current = true;
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos || line[0] == '#') continue;
        const auto key = line.substr(0, eq);
        const auto value = line.substr(eq + 1);
        if (key == "active") {
            active_key = value;
            legacy = false;
            continue;
        }
        if (legacy) have_current = true;
        if (key == "instance") current.instance_url = value;
        else if (key == "username") current.username = value;
        else if (key == "jwt") current.jwt = value;
    }
    flush();
    if (legacy) {
        contents.active = contents.accounts.empty() ? -1 : 0;
        return contents;
    }
    for (size_t i = 0; i < contents.accounts.size(); ++i) {
        const auto& account = contents.accounts[i];
        if (active_key == account.instance_url + " " + account.username) contents.active = static_cast<int>(i);
    }
    return contents;
}

bool AccountStore::write(const Contents& contents) const {
    std::error_code ec;
    const std::filesystem::path path(path_);
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);

    std::string text = "# Lemmy Zero logins. Delete this file to log out of every account.\n";
    if (contents.active >= 0 && contents.active < static_cast<int>(contents.accounts.size())) {
        const auto& active = contents.accounts[static_cast<size_t>(contents.active)];
        text += "active=" + active.instance_url + " " + active.username + "\n";
    } else {
        text += "active=\n";
    }
    for (const auto& account : contents.accounts) {
        text += "[account]\ninstance=" + account.instance_url + "\nusername=" + account.username +
                "\njwt=" + account.jwt + "\n";
    }

    // Write a private temp file, then rename it over the old one.
    const std::string tmp = path_ + ".tmp";
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return false;
    ::fchmod(fd, 0600);
    const bool written = ::write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size());
    ::fsync(fd);
    ::close(fd);
    if (!written || std::rename(tmp.c_str(), path_.c_str()) != 0) {
        std::remove(tmp.c_str());
        return false;
    }
    return true;
}

std::vector<Account> AccountStore::load_all() const {
    return read().accounts;
}

std::optional<Account> AccountStore::load() const {
    auto contents = read();
    if (contents.active < 0) return std::nullopt;
    return contents.accounts[static_cast<size_t>(contents.active)];
}

std::optional<Account> AccountStore::find(const std::string& instance_url) const {
    for (const auto& account : read().accounts) {
        if (account.instance_url == instance_url) return account;
    }
    return std::nullopt;
}

bool AccountStore::save(const Account& account) const {
    auto contents = read();
    auto it = std::find_if(contents.accounts.begin(), contents.accounts.end(),
                           [&account](const Account& a) { return a.same_as(account); });
    if (it != contents.accounts.end()) {
        *it = account;
        contents.active = static_cast<int>(it - contents.accounts.begin());
    } else {
        contents.accounts.push_back(account);
        contents.active = static_cast<int>(contents.accounts.size()) - 1;
    }
    return write(contents);
}

bool AccountStore::set_active(const std::optional<Account>& account) const {
    auto contents = read();
    contents.active = -1;
    if (account) {
        for (size_t i = 0; i < contents.accounts.size(); ++i) {
            if (contents.accounts[i].same_as(*account)) contents.active = static_cast<int>(i);
        }
        if (contents.active < 0) return false;
    }
    return write(contents);
}

void AccountStore::clear() const {
    auto contents = read();
    if (contents.active >= 0) {
        contents.accounts.erase(contents.accounts.begin() + contents.active);
        contents.active = -1;
    }
    if (contents.accounts.empty()) {
        std::remove(path_.c_str());
        return;
    }
    write(contents);
}

} // namespace app
