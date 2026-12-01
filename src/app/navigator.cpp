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

// How often the unread count is polled while logged in.
constexpr uint32_t kUnreadPollMs = 3 * 60 * 1000;

} // namespace

Navigator::Navigator(viewmodel::BaseViewModel& view_model,
                     AssetManager& assets,
                     UiDispatcher& dispatcher,
                     ToastFn toast,
                     SaveFn save,
                     AccountStore accounts)
    : view_model_(view_model),
      assets_(assets),
      dispatcher_(dispatcher),
      toast_(std::move(toast)),
      save_(std::move(save)),
      accounts_(std::move(accounts)),
      images_(std::make_unique<lemmy::ImageLoader>(
          [this](lemmy::UiTask task) { dispatcher_.post(std::move(task)); })),
      articles_(std::make_unique<lemmy::ArticleLoader>(
          [this](lemmy::UiTask task) { dispatcher_.post(std::move(task)); })) {}

Navigator::~Navigator() {
    lv_async_call_cancel(flush_cb, this);
    lv_async_call_cancel(refresh_unread_cb, this);
    if (unread_timer_) lv_timer_delete(unread_timer_);
    // Screens first: they may reference the client.
    while (!stack_.empty()) stack_.pop_back();
    retire(std::move(pending_client_));
    retire(std::move(client_));
    images_.reset();
    articles_.reset();
}

std::unique_ptr<lemmy::Client> Navigator::make_client(const std::string& url) {
    auto client = std::make_unique<lemmy::Client>(
        url, [this](lemmy::UiTask task) { dispatcher_.post(std::move(task)); });
    auto account = accounts_.load();
    if (!account || account->instance_url != url) {
        // Use a saved login for this instance, if there is one.
        account = accounts_.find(url);
        if (account) accounts_.set_active(account);
    }
    if (account && account->instance_url == url) client->set_auth(account->jwt);
    return client;
}

namespace {

bool is_auth_error(const lemmy::Error& error) {
    return error.code == "not_logged_in" || error.code == "incorrect_login" ||
           error.http_status == 401;
}

} // namespace

void Navigator::fetch_site(lemmy::Client& client,
                           std::function<void(lemmy::Result<lemmy::Site>)> done) {
    lemmy::Client* raw = &client;
    auto alive = [this, raw] { return raw == client_.get() || raw == pending_client_.get(); };
    client.get_site([this, raw, alive, done](lemmy::Result<lemmy::Site> result) {
        if (!alive()) return;
        const auto* error = std::get_if<lemmy::Error>(&result);
        const auto* site = std::get_if<lemmy::Site>(&result);
        const bool rejected = raw->has_auth() && ((error && is_auth_error(*error)) || (site && !site->logged_in));
        if (rejected) {
            // The saved login no longer works (expired or revoked).
            LOG_WARN("saved login was rejected by {}", raw->instance_url());
            raw->set_auth("");
            accounts_.clear();
            toast("Your login expired. Press a to log in again.", screen::ToastKind::Warning);
            if (error) {
                fetch_site(*raw, done);
                return;
            }
        }
        if (site) {
            const bool was_logged_in = site_.logged_in;
            site_ = *site;
            if (raw == client_.get() || !was_logged_in) {
                // Refresh the badge once the connection settles (deferred so
                // a pending client has become the current one).
                lv_async_call(refresh_unread_cb, this);
            }
            LOG_INFO("connected to {} (Lemmy {}){}", site_.name, site_.version,
                     site_.logged_in ? " as " + site_.me.name : "");
        }
        if (done) done(std::move(result));
    });
}

void Navigator::start() {
    const auto url = lemmy::normalize_instance_url(view_model_.settings().instance_url);
    if (url.empty()) {
        reset_to(std::make_unique<screen::InstanceScreen>(*this, view_model_, assets_));
        return;
    }
    client_ = make_client(url);
    // Assume the saved login works until the server says otherwise, so the
    // Subscribed feed can load right away.
    site_.logged_in = client_->has_auth();
    auto& listing = view_model_.settings().listing;
    if (!site_.logged_in && listing == lemmy::ListingType::Subscribed) listing = lemmy::ListingType::Local;
    open_home();
    // Site info (e.g. whether downvotes are enabled) arrives in the background.
    const bool assumed_login = site_.logged_in;
    fetch_site(*client_, [this, assumed_login](lemmy::Result<lemmy::Site>) {
        if (assumed_login && !site_.logged_in) {
            if (view_model_.settings().listing == lemmy::ListingType::Subscribed) {
                view_model_.settings().listing = lemmy::ListingType::Local;
            }
            open_home();
        }
    });
}

void Navigator::connect(const std::string& instance_url,
                        std::function<void(const lemmy::Error&)> failed) {
    pending_client_ = make_client(instance_url);
    fetch_site(*pending_client_, [this, instance_url, failed](lemmy::Result<lemmy::Site> result) {
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            LOG_WARN("could not connect to {}: {} {}", instance_url, error->message, error->detail);
            retire(std::move(pending_client_));
            if (failed) failed(*error);
            return;
        }
        view_model_.settings().instance_url = instance_url;
        auto& listing = view_model_.settings().listing;
        if (!site_.logged_in && listing == lemmy::ListingType::Subscribed) listing = lemmy::ListingType::Local;
        save_settings();
        retire(std::move(client_));
        client_ = std::move(pending_client_);
        open_home();
        refresh_unread();
    });
}

void Navigator::login(const std::string& username_or_email,
                      const std::string& password,
                      const std::string& totp,
                      std::function<void(const lemmy::Error*)> done) {
    lemmy::Client* client = client_.get();
    if (!client) {
        lemmy::Error error{0, "not_connected", "Pick an instance first"};
        done(&error);
        return;
    }
    client->login(username_or_email, password, totp,
                  [this, client, username_or_email, done](lemmy::Result<lemmy::LoginResponse> result) {
        if (client != client_.get()) return;
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            done(error);
            return;
        }
        const auto& response = std::get<lemmy::LoginResponse>(result);
        if (response.jwt.empty()) {
            lemmy::Error error{0, "no_token",
                               response.verify_email_sent ? "Check your email to verify your account"
                                                          : "Your sign-up is awaiting approval"};
            done(&error);
            return;
        }
        const std::string jwt = response.jwt;
        client->set_auth(jwt);
        fetch_site(*client, [this, client, jwt, username_or_email, done](lemmy::Result<lemmy::Site> site) {
            if (client != client_.get()) return;
            if (auto* error = std::get_if<lemmy::Error>(&site)) {
                done(error);
                return;
            }
            if (!site_.logged_in) {
                lemmy::Error error{0, "login", "The server didn't accept the login"};
                done(&error);
                return;
            }
            const std::string name = site_.me.name.empty() ? username_or_email : site_.me.name;
            if (!accounts_.save({client->instance_url(), name, jwt})) {
                LOG_WARN("could not save login to {}", accounts_.path());
                toast("Logged in, but couldn't save the login", screen::ToastKind::Warning);
            } else {
                toast("Logged in as " + name, screen::ToastKind::Success);
            }
            view_model_.settings().listing = lemmy::ListingType::Subscribed;
            save_settings();
            done(nullptr);
            open_home();
        });
    });
}

void Navigator::logout() {
    if (auto account = accounts_.load()) lemmy::Client::revoke_token(account->instance_url, account->jwt);
    accounts_.clear();
    if (client_) client_->set_auth("");
    site_.logged_in = false;
    site_.me = {};
    site_.follows.clear();
    view_model_.set_unread(0);
    if (view_model_.settings().listing == lemmy::ListingType::Subscribed) {
        view_model_.settings().listing = lemmy::ListingType::Local;
        save_settings();
    }
    toast("Logged out", screen::ToastKind::Info);
    open_home();
    if (client_) fetch_site(*client_, nullptr);
}

std::vector<screen::SavedAccount> Navigator::accounts() const {
    std::vector<screen::SavedAccount> out;
    const auto active = accounts_.load();
    for (const auto& account : accounts_.load_all()) {
        out.push_back({account.instance_url, account.username,
                       active && active->same_as(account) && site_.logged_in});
    }
    return out;
}

void Navigator::switch_account(const screen::SavedAccount& saved) {
    std::optional<Account> target;
    for (const auto& account : accounts_.load_all()) {
        if (account.instance_url == saved.instance_url && account.username == saved.username) target = account;
    }
    if (!target) return;
    accounts_.set_active(target);
    view_model_.settings().listing = lemmy::ListingType::Subscribed;
    view_model_.set_unread(0);
    toast("Switching to " + target->username + "@" + lemmy::instance_host(target->instance_url),
          screen::ToastKind::Info);
    connect(target->instance_url, [this](const lemmy::Error& error) {
        toast("Couldn't switch: " + error.message, screen::ToastKind::Error);
    });
}

void Navigator::refresh_site(std::function<void()> done) {
    if (!client_) return;
    fetch_site(*client_, [done](lemmy::Result<lemmy::Site>) {
        if (done) done();
    });
}

void Navigator::refresh_unread() {
    if (!unread_timer_) {
        unread_timer_ = lv_timer_create(unread_timer_cb, kUnreadPollMs, this);
    }
    if (!client_ || !site_.logged_in || !client_->has_auth()) {
        view_model_.set_unread(0);
        return;
    }
    if (unread_in_flight_) return;
    unread_in_flight_ = true;
    lemmy::Client* raw = client_.get();
    client_->unread_count([this, raw](lemmy::Result<lemmy::UnreadCounts> result) {
        unread_in_flight_ = false;
        if (raw != client_.get() || !site_.logged_in) return;
        if (auto* counts = std::get_if<lemmy::UnreadCounts>(&result)) {
            view_model_.set_unread(static_cast<int32_t>(counts->total()));
        } else {
            LOG_WARN("unread count failed: {}", std::get<lemmy::Error>(result).message);
        }
    });
}

void Navigator::adjust_unread(int delta) {
    view_model_.set_unread(view_model_.unread() + delta);
}

void Navigator::refresh_unread_cb(void* user_data) {
    static_cast<Navigator*>(user_data)->refresh_unread();
}

void Navigator::unread_timer_cb(lv_timer_t* timer) {
    static_cast<Navigator*>(lv_timer_get_user_data(timer))->refresh_unread();
}

void Navigator::open_home() {
    reset_to(std::make_unique<screen::FeedScreen>(*this, view_model_, assets_));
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
