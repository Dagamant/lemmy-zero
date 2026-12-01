/*
 * SPDX-License-Identifier: MIT
 *
 * What screens need from the application: navigation, the API client,
 * settings persistence and toasts. Implemented by app::Navigator.
 */

#pragma once

#include "article_loader.h"
#include "client.h"
#include "image_loader.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace screen {

class BaseScreen;

// A saved login, as listed in the account switcher.
struct SavedAccount {
    std::string instance_url;
    std::string username;
    bool active{};
};

enum class ToastKind { Info, Success, Warning, Error };

class Host {
public:
    virtual ~Host() = default;

    // Navigation changes are deferred to the next LVGL tick, so a screen may
    // call these from its own key handler or callbacks.
    virtual void push(std::unique_ptr<BaseScreen> screen) = 0;
    virtual void pop() = 0;
    virtual void reset_to(std::unique_ptr<BaseScreen> screen) = 0;

    // nullptr until an instance is chosen.
    virtual lemmy::Client* client() = 0;
    // Info about the connected instance (empty until connected).
    virtual const lemmy::Site& site() const = 0;
    // Checks that instance_url (normalized) is a Lemmy instance, then switches
    // to it, saves it as the default and opens its feed. On failure, `failed`
    // is called with the error and nothing changes.
    virtual void connect(const std::string& instance_url,
                         std::function<void(const lemmy::Error&)> failed) = 0;

    // Account. logged_in() follows site().logged_in.
    virtual bool logged_in() const = 0;
    // Logs in on the current instance and saves the token. On success the
    // app opens the Subscribed feed; `done` gets nullptr. On failure `done`
    // gets the error (code "missing_totp_token" means ask for a 2FA code).
    virtual void login(const std::string& username_or_email,
                       const std::string& password,
                       const std::string& totp,
                       std::function<void(const lemmy::Error*)> done) = 0;
    virtual void logout() = 0;
    // Saved logins (several instances or users), and switching between them.
    // Switching connects to the account's instance and opens its feed.
    virtual std::vector<SavedAccount> accounts() const = 0;
    virtual void switch_account(const SavedAccount& account) = 0;
    // Fetches the site info again (e.g. after a block); `done` may be null.
    virtual void refresh_site(std::function<void()> done) = 0;

    // Unread inbox count shown in the title bar. refresh_unread() asks the
    // server now (it is also polled every few minutes while logged in);
    // adjust_unread() changes the shown count locally, e.g. after marking
    // something read.
    virtual void refresh_unread() = 0;
    virtual void adjust_unread(int delta) = 0;

    // Shared image downloader and cache.
    virtual lemmy::ImageLoader& images() = 0;
    // Shared web page downloader for the reader view.
    virtual lemmy::ArticleLoader& articles() = 0;

    virtual void save_settings() = 0;
    virtual void toast(const std::string& message, ToastKind kind = ToastKind::Info) = 0;
};

} // namespace screen
