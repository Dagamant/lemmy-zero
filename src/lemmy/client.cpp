/*
 * SPDX-License-Identifier: MIT
 */

#include "client.h"

#include "http.h"
#include "parse.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <condition_variable>
#include <deque>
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
    void get(std::string url, ParseFn parse_fn, Callback<T> cb) {
        enqueue([this, url = std::move(url), parse_fn, cb = std::move(cb)]() mutable {
            auto result = interpret<T>(http::get(url, "application/json"), parse_fn);
            if (stopping) return;
            post_to_ui([cb = std::move(cb), result = std::move(result)]() mutable {
                cb(std::move(result));
            });
        });
    }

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

void Client::list_posts(ListingType type,
                        PostSort sort,
                        std::optional<int64_t> community_id,
                        const std::string& page_cursor,
                        int limit,
                        Callback<PostPage> cb) {
    std::string url = impl_->api("/post/list") + "?sort=" + to_string(sort) +
                      "&limit=" + std::to_string(limit);
    if (community_id) {
        url += "&community_id=" + std::to_string(*community_id);
    } else {
        url += std::string("&type_=") + to_string(type);
    }
    if (!page_cursor.empty()) {
        url += "&page_cursor=" + http::url_encode(page_cursor);
    }
    impl_->get<PostPage>(std::move(url), parse::post_list, std::move(cb));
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
