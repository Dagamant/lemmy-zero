/*
 * SPDX-License-Identifier: MIT
 *
 * Owns the screen stack and the Lemmy client, and routes keys to the top
 * screen. Implements screen::Host for the screens.
 */

#pragma once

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
              SaveFn save);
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
    lemmy::ImageLoader& images() override { return *images_; }
    void save_settings() override;
    void toast(const std::string& message, screen::ToastKind kind) override;

private:
    std::unique_ptr<lemmy::Client> make_client(const std::string& url);
    void schedule(std::function<void()> op);
    static void flush_cb(void* user_data);
    void flush();
    void show_top();

    viewmodel::BaseViewModel& view_model_;
    AssetManager& assets_;
    UiDispatcher& dispatcher_;
    ToastFn toast_;
    SaveFn save_;
    std::unique_ptr<lemmy::ImageLoader> images_;
    std::unique_ptr<lemmy::Client> client_;
    std::unique_ptr<lemmy::Client> pending_client_;
    lemmy::Site site_;
    std::vector<std::unique_ptr<screen::BaseScreen>> stack_;
    std::vector<std::function<void()>> pending_ops_;
    bool flush_scheduled_{false};
};

} // namespace app
