/*
 * SPDX-License-Identifier: MIT
 */

#include "navigator.h"

#include "feed_screen.h"
#include "instance_screen.h"
#include "logger.h"

#include <thread>

namespace app {
namespace {

// Destroying a client waits for its in-flight request; do that off the UI
// thread so switching instances never freezes the screen.
void retire(std::unique_ptr<lemmy::Client> client) {
    if (!client) return;
    std::thread([doomed = std::move(client)]() mutable { doomed.reset(); }).detach();
}

} // namespace

Navigator::Navigator(viewmodel::BaseViewModel& view_model,
                     AssetManager& assets,
                     UiDispatcher& dispatcher,
                     ToastFn toast,
                     SaveFn save)
    : view_model_(view_model),
      assets_(assets),
      dispatcher_(dispatcher),
      toast_(std::move(toast)),
      save_(std::move(save)),
      images_(std::make_unique<lemmy::ImageLoader>(
          [this](lemmy::UiTask task) { dispatcher_.post(std::move(task)); })) {}

Navigator::~Navigator() {
    lv_async_call_cancel(flush_cb, this);
    // Screens first: they may reference the client.
    while (!stack_.empty()) stack_.pop_back();
    retire(std::move(pending_client_));
    retire(std::move(client_));
    images_.reset();
}

std::unique_ptr<lemmy::Client> Navigator::make_client(const std::string& url) {
    return std::make_unique<lemmy::Client>(
        url, [this](lemmy::UiTask task) { dispatcher_.post(std::move(task)); });
}

void Navigator::start() {
    const auto url = lemmy::normalize_instance_url(view_model_.settings().instance_url);
    if (url.empty()) {
        reset_to(std::make_unique<screen::InstanceScreen>(*this, view_model_, assets_));
        return;
    }
    client_ = make_client(url);
    reset_to(std::make_unique<screen::FeedScreen>(*this, view_model_, assets_));
    // Site info (e.g. whether downvotes are enabled) arrives in the background.
    client_->get_site([this](lemmy::Result<lemmy::Site> result) {
        if (auto* site = std::get_if<lemmy::Site>(&result)) {
            site_ = *site;
            LOG_INFO("connected to {} (Lemmy {})", site_.name, site_.version);
        }
    });
}

void Navigator::connect(const std::string& instance_url,
                        std::function<void(const lemmy::Error&)> failed) {
    pending_client_ = make_client(instance_url);
    pending_client_->get_site([this, instance_url, failed](lemmy::Result<lemmy::Site> result) {
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            LOG_WARN("could not connect to {}: {} {}", instance_url, error->message, error->detail);
            retire(std::move(pending_client_));
            if (failed) failed(*error);
            return;
        }
        site_ = std::get<lemmy::Site>(result);
        LOG_INFO("connected to {} (Lemmy {})", site_.name, site_.version);
        view_model_.settings().instance_url = instance_url;
        save_settings();
        retire(std::move(client_));
        client_ = std::move(pending_client_);
        reset_to(std::make_unique<screen::FeedScreen>(*this, view_model_, assets_));
    });
}

void Navigator::save_settings() {
    if (save_) save_();
}

void Navigator::toast(const std::string& message, screen::ToastKind kind) {
    if (toast_) toast_(message, kind);
}

bool Navigator::handle_key(uint32_t key) {
    auto* screen = top();
    return screen && screen->handle_key(key);
}

void Navigator::push(std::unique_ptr<screen::BaseScreen> screen) {
    auto* raw = screen.release();
    schedule([this, raw] {
        stack_.emplace_back(raw);
        show_top();
    });
}

void Navigator::pop() {
    schedule([this] {
        if (stack_.size() <= 1) return;
        // Load the screen below before deleting the top one.
        auto top_screen = std::move(stack_.back());
        stack_.pop_back();
        show_top();
        top_screen.reset();
    });
}

void Navigator::reset_to(std::unique_ptr<screen::BaseScreen> screen) {
    auto* raw = screen.release();
    schedule([this, raw] {
        std::unique_ptr<screen::BaseScreen> next(raw);
        // Show the new screen before deleting the old ones (LVGL needs an
        // active screen at all times).
        stack_.push_back(std::move(next));
        show_top();
        stack_.erase(stack_.begin(), stack_.end() - 1);
    });
}

void Navigator::show_top() {
    auto* screen = top();
    if (!screen || !screen->root()) return;
    lv_screen_load(screen->root());
    screen->refresh_title();
    screen->on_shown();
}

void Navigator::schedule(std::function<void()> op) {
    pending_ops_.push_back(std::move(op));
    if (!flush_scheduled_) {
        flush_scheduled_ = lv_async_call(flush_cb, this) == LV_RESULT_OK;
    }
}

void Navigator::flush_cb(void* user_data) {
    static_cast<Navigator*>(user_data)->flush();
}

void Navigator::flush() {
    flush_scheduled_ = false;
    auto ops = std::move(pending_ops_);
    pending_ops_.clear();
    for (auto& op : ops) op();
}

} // namespace app
