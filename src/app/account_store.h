/*
 * SPDX-License-Identifier: MIT
 *
 * Saves the logged-in account (instance, username, login token) in a file
 * only the current user can read (mode 0600), next to the settings file.
 * The password is never stored.
 */

#pragma once

#include <optional>
#include <string>

namespace app {

struct Account {
    std::string instance_url;  // normalized, e.g. https://lemmy.world
    std::string username;
    std::string jwt;
};

class AccountStore {
public:
    explicit AccountStore(std::string path) : path_(std::move(path)) {}

    std::optional<Account> load() const;
    bool save(const Account& account) const;
    void clear() const;
    const std::string& path() const { return path_; }

private:
    std::string path_;
};

} // namespace app
