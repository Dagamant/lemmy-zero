/*
 * SPDX-License-Identifier: MIT
 *
 * Saves logins (instance, username, login token) in a file only the current
 * user can read (mode 0600), next to the settings file. Several accounts
 * can be saved; one is active. The password is never stored.
 */

#pragma once

#include <optional>
#include <string>
#include <vector>

namespace app {

struct Account {
    std::string instance_url;  // normalized, e.g. https://lemmy.world
    std::string username;
    std::string jwt;

    bool same_as(const Account& other) const;
};

class AccountStore {
public:
    explicit AccountStore(std::string path) : path_(std::move(path)) {}

    std::vector<Account> load_all() const;
    // The active account, if any.
    std::optional<Account> load() const;
    // The first saved account for an instance.
    std::optional<Account> find(const std::string& instance_url) const;
    // Adds or updates the account (same instance and username) and makes it active.
    bool save(const Account& account) const;
    // Makes a saved account active; nullopt leaves none active (logged out).
    bool set_active(const std::optional<Account>& account) const;
    // Forgets the active account (log out); other accounts stay saved.
    void clear() const;
    const std::string& path() const { return path_; }

private:
    struct Contents {
        std::vector<Account> accounts;
        int active{-1};
    };
    Contents read() const;
    bool write(const Contents& contents) const;

    std::string path_;
};

} // namespace app
