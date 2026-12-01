/*
 * SPDX-License-Identifier: MIT
 *
 * Downloads a web page on a background thread and extracts its article for
 * the reader view. Only the newest request is kept: starting another one
 * cancels the one in flight. Results arrive through `post_to_ui`, like Client.
 */

#pragma once

#include "client.h"
#include "reader.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace lemmy {

struct WebPage {
    std::string url;            // final URL, after redirects
    std::string content_type;   // lower case, without parameters
    reader::Article article;    // for HTML and plain text pages
    std::string error;          // empty on success
    bool is_image{false};       // the link points at a picture
};

class ArticleLoader {
public:
    using Callback = std::function<void(WebPage page)>;

    explicit ArticleLoader(PostToUi post_to_ui);
    ~ArticleLoader();

    ArticleLoader(const ArticleLoader&) = delete;
    ArticleLoader& operator=(const ArticleLoader&) = delete;

    // Replaces any request in progress (its callback is not called).
    void load(const std::string& url, Callback callback);
    // Drops the request in progress, if any.
    void cancel();

    // Turns a fetched response into a page; exposed for tests.
    static WebPage parse(const std::string& url, const std::string& content_type,
                         const std::string& body);

private:
    struct Job {
        std::string url;
        Callback callback;
        unsigned id;
    };
    void run();

    PostToUi post_to_ui_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::optional<Job> next_;
    unsigned current_id_{0};
    bool stopping_{false};
    std::atomic<bool> cancel_{false};
    std::thread worker_;
};

} // namespace lemmy
