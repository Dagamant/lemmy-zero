/*
 * SPDX-License-Identifier: MIT
 *
 * Owns the screen stack and the Lemmy client, and routes keys to the top
 * screen. Implements screen::Host for the screens.
 */

#pragma once

#include "account_store.h"
#include "asset_manager.h"
#include "base_screen.h"
#include "base_viewmodel.h"
#include "host.h"
#include "ui_dispatcher.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace app {

class Navigator : public screen::Host {
public:
    using ToastFn = std::function<void(const std::string&, screen::ToastKind)>;
    using SaveFn = std::function<void()>;

    Navigator(viewmodel::BaseViewModel& view_model,
              AssetManager& assets,
              UiDispatcher& dispatcher,
              ToastFn toast,
              SaveFn save,
              AccountStore accounts);
    ~Navigator() override;

    // Opens the saved instance's feed, or the instance picker.
    void start();

    bool handle_key(uint32_t key);
    size_t depth() const { return stack_.size(); }
    screen::BaseScreen* top() const { return stack_.empty() ? nullptr : stack_.back().get(); }

    // screen::Host
    void push(std::unique_ptr<screen::BaseScreen> screen) override;
    void pop() override;
    void reset_to(std::unique_ptr<screen::BaseScreen> screen) override;
    lemmy::Client* client() override { return client_.get(); }
    const lemmy::Site& site() const override { return site_; }
    void connect(const std::string& instance_url,
                 std::function<void(const lemmy::Error&)> failed) override;
    bool logged_in() const override { return site_.logged_in; }
    void login(const std::string& username_or_email,
               const std::string& password,
               const std::string& totp,
               std::function<void(const lemmy::Error*)> done) override;
    void logout() override;
    std::vector<screen::SavedAccount> accounts() const override;
    void switch_account(const screen::SavedAccount& account) override;
    void refresh_site(std::function<void()> done) override;
    lemmy::ImageLoader& images() override { return *images_; }
    lemmy::ArticleLoader& articles() override { return *articles_; }
    void refresh_unread() override;
    void adjust_unread(int delta) override;
    void save_settings() override;
    void toast(const std::string& message, screen::ToastKind kind) override;

private:
    // Client for `url`, with the saved login if it belongs to that instance.
    std::unique_ptr<lemmy::Client> make_client(const std::string& url);
    // Applies a fetched site; drops a saved login the server no longer accepts.
    void fetch_site(lemmy::Client& client, std::function<void(lemmy::Result<lemmy::Site>)> done);
    void open_home();
    void schedule(std::function<void()> op);
    static void flush_cb(void* user_data);
    void flush();
    void show_top();
    static void unread_timer_cb(lv_timer_t* timer);
    static void refresh_unread_cb(void* user_data);

    viewmodel::BaseViewModel& view_model_;
    AssetManager& assets_;
    UiDispatcher& dispatcher_;
    ToastFn toast_;
    SaveFn save_;
    AccountStore accounts_;
    std::unique_ptr<lemmy::ImageLoader> images_;
    std::unique_ptr<lemmy::ArticleLoader> articles_;
    std::unique_ptr<lemmy::Client> client_;
    std::unique_ptr<lemmy::Client> pending_client_;
    lemmy::Site site_;
    std::vector<std::unique_ptr<screen::BaseScreen>> stack_;
    std::vector<std::function<void()>> pending_ops_;
    bool flush_scheduled_{false};
    lv_timer_t* unread_timer_{nullptr};
    bool unread_in_flight_{false};
};

} // namespace app
