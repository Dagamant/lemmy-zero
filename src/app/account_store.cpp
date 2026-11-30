/*
 * SPDX-License-Identifier: MIT
 */

#include "account_store.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <fstream>

namespace app {

std::optional<Account> AccountStore::load() const {
    std::ifstream in(path_);
    if (!in) return std::nullopt;
    Account account;
    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const auto key = line.substr(0, eq);
        const auto value = line.substr(eq + 1);
        if (key == "instance") account.instance_url = value;
        else if (key == "username") account.username = value;
        else if (key == "jwt") account.jwt = value;
    }
    if (account.instance_url.empty() || account.jwt.empty()) return std::nullopt;
    return account;
}

bool AccountStore::save(const Account& account) const {
    std::error_code ec;
    const std::filesystem::path path(path_);
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);

    // Write a private temp file, then rename it over the old one.
    const std::string tmp = path_ + ".tmp";
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return false;
    ::fchmod(fd, 0600);
    const std::string text = "# Lemmy Zero login. Delete this file to log out.\n"
                             "instance=" + account.instance_url + "\n" +
                             "username=" + account.username + "\n" +
                             "jwt=" + account.jwt + "\n";
    const bool written = ::write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size());
    ::fsync(fd);
    ::close(fd);
    if (!written || std::rename(tmp.c_str(), path_.c_str()) != 0) {
        std::remove(tmp.c_str());
        return false;
    }
    return true;
}

void AccountStore::clear() const {
    std::remove(path_.c_str());
}

} // namespace app
