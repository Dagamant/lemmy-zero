/*
 * SPDX-License-Identifier: MIT
 */

#include "client.h"

#include "http.h"
#include "parse.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <sstream>
#include <mutex>
#include <thread>

namespace lemmy {
namespace {

std::string friendly_error(const std::string& code) {
    if (code == "couldnt_find_post") return "Post not found";
    if (code == "couldnt_find_community") return "Community not found";
    if (code == "rate_limit_error") return "Rate limited, try again shortly";
    if (code == "not_logged_in") return "You need to log in";
    if (code == "instance_is_private") return "This instance is private";
    if (code == "incorrect_login") return "Wrong username or password";
    if (code == "missing_totp_token") return "Enter your 2FA code";
    if (code == "incorrect_totp_token") return "Wrong 2FA code";
    if (code == "email_not_verified") return "Verify your email first";
    if (code == "registration_application_pending") return "Your sign-up is still awaiting approval";
    if (code == "registration_denied") return "Your sign-up was denied";
    if (code == "site_ban" || code == "banned_from_community") return "You are banned";
    if (code == "deleted") return "Your account is deleted";
    if (code == "locked") return "This post is locked";
    if (code == "couldnt_like_post" || code == "couldnt_like_comment") return "Couldn't vote";
    if (code == "couldnt_save_post" || code == "couldnt_save_comment") return "Couldn't save";
    if (code == "community_follower_already_exists") return "Already subscribed";
    if (code == "unknown_endpoint" || code == "unknown") return "Not supported by this instance";
    if (code == "no_post_edit_allowed" || code == "no_comment_edit_allowed") return "You can't edit that";
    if (code == "couldnt_create_comment") return "Couldn't post the comment";
    if (code == "couldnt_create_post") return "Couldn't create the post";
    if (code == "only_mods_can_post_in_community") return "Only moderators can post here";
    if (code == "invalid_post_title") return "The title isn't allowed";
    if (code == "invalid_url") return "That link isn't valid";
    if (code == "post_title_too_long") return "The title is too long";
    if (code == "couldnt_find_person") return "User not found";
    if (code == "cant_block_yourself") return "You can't block yourself";
    if (code == "cant_block_admin") return "Admins can't be blocked";
    if (code == "cant_block_local_instance") return "You can't block your own instance";
    if (code == "person_block_already_exists" || code == "community_block_already_exists" ||
        code == "instance_block_already_exists")
        return "Already blocked";
    if (code == "couldnt_create_private_message") return "Couldn't send the message";
    if (code == "couldnt_update_private_message") return "Couldn't update the message";
    if (code == "couldnt_update_comment_reply" || code == "couldnt_update_person_mention") return "Couldn't mark it read";
    if (code == "couldnt_mark_all_as_read") return "Couldn't mark everything read";
    if (code == "person_is_blocked" || code == "person_blocked") return "You can't message this user";
    if (code == "image_upload_disabled") return "This instance doesn't allow image uploads";
    if (code == "file_too_large" || code.find("too large") != std::string::npos) return "The image is too large";
    return code;
}

// Runs `parse_fn` on a successful body; turns any failure into an Error.
template <typename T, typename ParseFn>
Result<T> interpret(const http::Response& response, ParseFn parse_fn) {
    if (!response.transport_error.empty()) {
        return Error{0, "network", response.transport_error, response.transport_detail};
    }
    if (response.status < 200 || response.status >= 300) {
        auto code = parse::error_code(response.body);
        auto message = code.empty() ? "HTTP " + std::to_string(response.status)
                                    : friendly_error(code);
        if (response.status == 429) message = "Rate limited, try again shortly";
        return Error{static_cast<int>(response.status), code, message};
    }
    try {
        return parse_fn(response.body);
    } catch (const std::exception& e) {
        return Error{static_cast<int>(response.status), "parse", "Unexpected response from server"};
    }
}

} // namespace

std::string normalize_instance_url(const std::string& input) {
    std::string value;
    for (char c : input) {
        if (!std::isspace(static_cast<unsigned char>(c))) value.push_back(c);
    }
    if (value.empty()) return {};

    std::string scheme = "https://";
    if (auto pos = value.find("://"); pos != std::string::npos) {
        scheme = value.substr(0, pos + 3);
        std::transform(scheme.begin(), scheme.end(), scheme.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (scheme != "http://" && scheme != "https://") return {};
        value = value.substr(pos + 3);
    }
    if (auto slash = value.find('/'); slash != std::string::npos) value.resize(slash);
    // Accept "!community@host" or "user@host" pastes by keeping the host.
    if (auto at = value.rfind('@'); at != std::string::npos) value = value.substr(at + 1);
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (value.empty() || value.find('.') == std::string::npos &&
                             value.rfind("localhost", 0) != 0) {
        return {};
    }
    return scheme + value;
}

#ifndef LEMMY_ZERO_VERSION
#define LEMMY_ZERO_VERSION "dev"
#endif

const char* app_version() {
    return LEMMY_ZERO_VERSION;
}

std::string instance_host(const std::string& url) {
    auto start = url.find("://");
    return start == std::string::npos ? url : url.substr(start + 3);
}

struct Client::Impl {
    using Job = std::function<void()>;

    Impl(std::string url, PostToUi post) : instance_url(std::move(url)), post_to_ui(std::move(post)) {
        worker = std::thread([this] { run(); });
    }

    ~Impl() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
            jobs.clear();
        }
        cv.notify_all();
        if (worker.joinable()) worker.join();
    }

    void enqueue(Job job) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            jobs.push_back(std::move(job));
        }
        cv.notify_one();
    }

    void run() {
        for (;;) {
            Job job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                cv.wait(lock, [this] { return stopping || !jobs.empty(); });
                if (stopping) return;
                job = std::move(jobs.front());
                jobs.pop_front();
            }
            job();
        }
    }

    std::string api(const std::string& path) const { return instance_url + "/api/v3" + path; }

    template <typename T, typename ParseFn>
    void send(http::Method method, std::string url, std::string body, ParseFn parse_fn, Callback<T> cb) {
        enqueue([this, method, url = std::move(url), body = std::move(body), parse_fn,
                 cb = std::move(cb)]() mutable {
            http::Request request;
            request.method = method;
            request.url = url;
            request.json_body = body;
            request.bearer_token = token();
            auto result = interpret<T>(http::perform(request), parse_fn);
            if (stopping) return;
            post_to_ui([cb = std::move(cb), result = std::move(result)]() mutable {
                cb(std::move(result));
            });
        });
    }

    template <typename T, typename ParseFn>
    void get(std::string url, ParseFn parse_fn, Callback<T> cb) {
        send<T>(http::Method::Get, std::move(url), {}, parse_fn, std::move(cb));
    }

    template <typename T, typename ParseFn>
    void post(const std::string& path, const nlohmann::json& body, ParseFn parse_fn, Callback<T> cb) {
        send<T>(http::Method::Post, api(path), body.dump(), parse_fn, std::move(cb));
    }

    template <typename T, typename ParseFn>
    void put(const std::string& path, const nlohmann::json& body, ParseFn parse_fn, Callback<T> cb) {
        send<T>(http::Method::Put, api(path), body.dump(), parse_fn, std::move(cb));
    }

    std::string token() const {
        std::lock_guard<std::mutex> lock(token_mutex);
        return jwt;
    }

    mutable std::mutex token_mutex;
    std::string jwt;
    std::string instance_url;
    PostToUi post_to_ui;
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<Job> jobs;
    std::atomic<bool> stopping{false};
    std::thread worker;
};

Client::Client(std::string instance_url, PostToUi post_to_ui) {
    http::global_init();
    impl_ = std::make_unique<Impl>(std::move(instance_url), std::move(post_to_ui));
}

Client::~Client() = default;

const std::string& Client::instance_url() const {
    return impl_->instance_url;
}

void Client::get_site(Callback<Site> cb) {
    impl_->get<Site>(impl_->api("/site"), parse::site, std::move(cb));
}

void Client::set_auth(const std::string& jwt) {
    std::lock_guard<std::mutex> lock(impl_->token_mutex);
    impl_->jwt = jwt;
}

bool Client::has_auth() const {
    return !impl_->token().empty();
}

void Client::login(const std::string& username_or_email,
                   const std::string& password,
                   const std::string& totp,
                   Callback<LoginResponse> cb) {
    nlohmann::json body = {{"username_or_email", username_or_email}, {"password", password}};
    if (!totp.empty()) body["totp_2fa_token"] = totp;
    impl_->post<LoginResponse>("/user/login", body, parse::login, std::move(cb));
}

namespace {
bool parse_success(const std::string&) { return true; }
} // namespace

void Client::revoke_token(const std::string& instance_url, const std::string& jwt) {
    if (instance_url.empty() || jwt.empty()) return;
    http::global_init();
    std::thread([url = instance_url + "/api/v3/user/logout", jwt] {
        http::Request request;
        request.method = http::Method::Post;
        request.url = url;
        request.json_body = "{}";
        request.bearer_token = jwt;
        http::perform(request);
    }).detach();
}

void Client::list_posts(const PostQuery& query, Callback<PostPage> cb) {
    std::string url = impl_->api("/post/list") + "?sort=" + to_string(query.sort) +
                      "&limit=" + std::to_string(query.limit);
    if (query.community_id) {
        url += "&community_id=" + std::to_string(*query.community_id);
    } else {
        url += std::string("&type_=") + to_string(query.type);
    }
    if (query.saved_only) url += "&saved_only=true";
    if (!query.page_cursor.empty()) {
        url += "&page_cursor=" + http::url_encode(query.page_cursor);
    }
    impl_->get<PostPage>(std::move(url), parse::post_list, std::move(cb));
}

void Client::vote_post(int64_t post_id, int score, Callback<Post> cb) {
    impl_->post<Post>("/post/like", {{"post_id", post_id}, {"score", score}}, parse::post_response,
                      std::move(cb));
}

void Client::vote_comment(int64_t comment_id, int score, Callback<Comment> cb) {
    impl_->post<Comment>("/comment/like", {{"comment_id", comment_id}, {"score", score}},
                         parse::comment_response, std::move(cb));
}

void Client::save_post(int64_t post_id, bool save, Callback<Post> cb) {
    impl_->put<Post>("/post/save", {{"post_id", post_id}, {"save", save}}, parse::post_response,
                     std::move(cb));
}

void Client::save_comment(int64_t comment_id, bool save, Callback<Comment> cb) {
    impl_->put<Comment>("/comment/save", {{"comment_id", comment_id}, {"save", save}},
                        parse::comment_response, std::move(cb));
}

void Client::follow_community(int64_t community_id, bool follow, Callback<Community> cb) {
    impl_->post<Community>("/community/follow", {{"community_id", community_id}, {"follow", follow}},
                           parse::community_response, std::move(cb));
}

void Client::mark_post_read(int64_t post_id, bool read, Callback<bool> cb) {
    // 0.19 accepts post_ids; older 0.19.x releases also read post_id.
    impl_->post<bool>("/post/mark_as_read",
                      {{"post_ids", nlohmann::json::array({post_id})}, {"post_id", post_id}, {"read", read}}, parse_success,
                      std::move(cb));
}

void Client::hide_post(int64_t post_id, bool hide, Callback<bool> cb) {
    impl_->post<bool>("/post/hide", {{"post_ids", nlohmann::json::array({post_id})}, {"hide", hide}}, parse_success,
                      std::move(cb));
}

void Client::create_comment(int64_t post_id, std::optional<int64_t> parent_id, const std::string& content,
                            Callback<Comment> cb) {
    nlohmann::json body = {{"post_id", post_id}, {"content", content}};
    if (parent_id) body["parent_id"] = *parent_id;
    impl_->post<Comment>("/comment", body, parse::comment_response, std::move(cb));
}

void Client::edit_comment(int64_t comment_id, const std::string& content, Callback<Comment> cb) {
    impl_->put<Comment>("/comment", {{"comment_id", comment_id}, {"content", content}}, parse::comment_response,
                        std::move(cb));
}

void Client::delete_comment(int64_t comment_id, bool deleted, Callback<Comment> cb) {
    impl_->post<Comment>("/comment/delete", {{"comment_id", comment_id}, {"deleted", deleted}},
                         parse::comment_response, std::move(cb));
}

namespace {
nlohmann::json post_fields(const PostDraft& draft) {
    nlohmann::json body = {{"name", draft.name}, {"nsfw", draft.nsfw}};
    if (!draft.url.empty()) body["url"] = draft.url;
    if (!draft.body.empty()) body["body"] = draft.body;
    return body;
}
} // namespace

void Client::create_post(const PostDraft& draft, Callback<Post> cb) {
    auto body = post_fields(draft);
    body["community_id"] = draft.community_id;
    impl_->post<Post>("/post", body, parse::post_response, std::move(cb));
}

void Client::edit_post(int64_t post_id, const PostDraft& draft, Callback<Post> cb) {
    auto body = post_fields(draft);
    body["post_id"] = post_id;
    impl_->put<Post>("/post", body, parse::post_response, std::move(cb));
}

void Client::delete_post(int64_t post_id, bool deleted, Callback<Post> cb) {
    impl_->post<Post>("/post/delete", {{"post_id", post_id}, {"deleted", deleted}}, parse::post_response,
                      std::move(cb));
}

namespace {
std::string image_content_type(const std::string& path) {
    std::string lower = path;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    auto ends = [&lower](const char* ext) {
        const std::string e(ext);
        return lower.size() >= e.size() && lower.compare(lower.size() - e.size(), e.size(), e) == 0;
    };
    if (ends(".png")) return "image/png";
    if (ends(".webp")) return "image/webp";
    if (ends(".gif")) return "image/gif";
    if (ends(".avif")) return "image/avif";
    return "image/jpeg";
}
} // namespace

void Client::upload_image(const std::string& path, Callback<UploadedImage> cb) {
    impl_->enqueue([impl = impl_.get(), path, cb = std::move(cb)]() mutable {
        Result<UploadedImage> result = Error{0, "file", "Couldn't read the image file"};
        std::ifstream in(path, std::ios::binary);
        if (in) {
            std::ostringstream data;
            data << in.rdbuf();
            http::Request request;
            request.method = http::Method::Post;
            request.url = impl->instance_url + "/pictrs/image";
            const auto jwt = impl->token();
            request.bearer_token = jwt;
            request.cookie = "jwt=" + jwt;  // Lemmy 0.19 reads either
            request.timeout_seconds = 180;
            const auto slash = path.find_last_of('/');
            request.file = http::FilePart{"images[]", slash == std::string::npos ? path : path.substr(slash + 1),
                                          image_content_type(path), data.str()};
            const std::string base = impl->instance_url;
            result = interpret<UploadedImage>(http::perform(request), [&base](const std::string& body) {
                return parse::upload(body, base);
            });
        }
        if (impl->stopping) return;
        impl->post_to_ui([cb = std::move(cb), result = std::move(result)]() mutable { cb(std::move(result)); });
    });
}

void Client::list_subscriptions(int page, int limit, Callback<std::vector<Community>> cb) {
    impl_->get<std::vector<Community>>(impl_->api("/community/list") + "?type_=Subscribed&sort=New&page=" +
                                           std::to_string(page) + "&limit=" + std::to_string(limit),
                                       parse::community_list, std::move(cb));
}

namespace {
std::string inbox_query(int page, int limit, bool unread_only) {
    return "?sort=New&page=" + std::to_string(page) + "&limit=" + std::to_string(limit) +
           "&unread_only=" + (unread_only ? "true" : "false");
}
} // namespace

void Client::list_replies(int page, int limit, bool unread_only, Callback<std::vector<InboxItem>> cb) {
    impl_->get<std::vector<InboxItem>>(impl_->api("/user/replies") + inbox_query(page, limit, unread_only),
                                       parse::replies, std::move(cb));
}

void Client::list_mentions(int page, int limit, bool unread_only, Callback<std::vector<InboxItem>> cb) {
    impl_->get<std::vector<InboxItem>>(impl_->api("/user/mention") + inbox_query(page, limit, unread_only),
                                       parse::mentions, std::move(cb));
}

void Client::list_private_messages(int page, int limit, bool unread_only, Callback<std::vector<InboxItem>> cb) {
    impl_->get<std::vector<InboxItem>>(impl_->api("/private_message/list") + "?page=" + std::to_string(page) +
                                           "&limit=" + std::to_string(limit) +
                                           "&unread_only=" + (unread_only ? "true" : "false"),
                                       parse::private_messages, std::move(cb));
}

void Client::unread_count(Callback<UnreadCounts> cb) {
    impl_->get<UnreadCounts>(impl_->api("/user/unread_count"), parse::unread_counts, std::move(cb));
}

void Client::mark_inbox_read(const InboxItem& item, bool read, Callback<bool> cb) {
    switch (item.kind) {
        case InboxKind::Reply:
            impl_->post<bool>("/comment/mark_as_read", {{"comment_reply_id", item.id}, {"read", read}},
                              parse_success, std::move(cb));
            break;
        case InboxKind::Mention:
            impl_->post<bool>("/user/mention/mark_as_read", {{"person_mention_id", item.id}, {"read", read}},
                              parse_success, std::move(cb));
            break;
        case InboxKind::Message:
            impl_->post<bool>("/private_message/mark_as_read", {{"private_message_id", item.id}, {"read", read}},
                              parse_success, std::move(cb));
            break;
    }
}

void Client::mark_all_read(Callback<bool> cb) {
    impl_->post<bool>("/user/mark_all_as_read", nlohmann::json::object(), parse_success, std::move(cb));
}

void Client::send_private_message(int64_t recipient_id, const std::string& content, Callback<InboxItem> cb) {
    impl_->post<InboxItem>("/private_message", {{"recipient_id", recipient_id}, {"content", content}},
                           parse::private_message_response, std::move(cb));
}

namespace {
std::string url_encode(const std::string& value) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : value) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}
} // namespace

void Client::search(const std::string& query, SearchType type, std::optional<int64_t> community_id, int page,
                    int limit, Callback<SearchResults> cb) {
    std::string url = impl_->api("/search") + "?q=" + url_encode(query) + "&type_=" + to_string(type) +
                      "&sort=TopAll&listing_type=All&page=" + std::to_string(page) +
                      "&limit=" + std::to_string(limit);
    if (community_id) url += "&community_id=" + std::to_string(*community_id);
    impl_->get<SearchResults>(std::move(url), parse::search, std::move(cb));
}

void Client::block_person(int64_t person_id, bool block, Callback<bool> cb) {
    impl_->post<bool>("/user/block", {{"person_id", person_id}, {"block", block}}, parse_success, std::move(cb));
}

void Client::block_community(int64_t community_id, bool block, Callback<bool> cb) {
    impl_->post<bool>("/community/block", {{"community_id", community_id}, {"block", block}}, parse_success,
                      std::move(cb));
}

void Client::block_instance(int64_t instance_id, bool block, Callback<bool> cb) {
    impl_->post<bool>("/site/block", {{"instance_id", instance_id}, {"block", block}}, parse_success, std::move(cb));
}

void Client::get_person(int64_t person_id, int page, int limit, Callback<PersonDetails> cb) {
    impl_->get<PersonDetails>(impl_->api("/user") + "?person_id=" + std::to_string(person_id) +
                                  "&sort=New&page=" + std::to_string(page) + "&limit=" + std::to_string(limit),
                              parse::person_details, std::move(cb));
}

void Client::get_community(int64_t community_id, Callback<CommunityDetails> cb) {
    impl_->get<CommunityDetails>(impl_->api("/community") + "?id=" + std::to_string(community_id),
                                 parse::community_details, std::move(cb));
}

void Client::get_post(int64_t post_id, Callback<PostDetail> cb) {
    impl_->get<PostDetail>(impl_->api("/post?id=" + std::to_string(post_id)),
                           parse::post_detail, std::move(cb));
}

void Client::list_comments(int64_t post_id,
                           CommentSort sort,
                           std::optional<int64_t> parent_id,
                           int max_depth,
                           int page,
                           int limit,
                           Callback<std::vector<Comment>> cb) {
    std::string url = impl_->api("/comment/list") + "?type_=All&sort=" + to_string(sort) +
                      "&max_depth=" + std::to_string(max_depth) +
                      "&page=" + std::to_string(page) + "&limit=" + std::to_string(limit);
    if (parent_id) {
        url += "&parent_id=" + std::to_string(*parent_id);
    } else {
        url += "&post_id=" + std::to_string(post_id);
    }
    impl_->get<std::vector<Comment>>(std::move(url), parse::comment_list, std::move(cb));
}

} // namespace lemmy
