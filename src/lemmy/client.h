/*
 * SPDX-License-Identifier: MIT
 *
 * Asynchronous Lemmy v3 API client.
 *
 * Requests run one at a time on a worker thread. Each result is handed to the
 * `post_to_ui` function given to the constructor, which must run it on the UI
 * thread (see app::UiDispatcher). Callbacks therefore never race with LVGL.
 *
 * Later milestones (login, voting, writing, inbox) add methods here; see
 * docs/LEMMY_API.md.
 */

#pragma once

#include "types.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <variant>

namespace lemmy {

struct Error {
    int http_status{};          // 0 for transport errors
    std::string code;           // Lemmy error code, e.g. "couldnt_find_post"
    std::string message;        // short, human-readable
    std::string detail;         // technical detail for logs (may be empty)
};

template <typename T>
using Result = std::variant<T, Error>;

template <typename T>
using Callback = std::function<void(Result<T>)>;

using UiTask = std::function<void()>;
using PostToUi = std::function<void(UiTask)>;

// "lemmy.world" -> "https://lemmy.world". A value that already has a scheme
// is kept (useful for http://localhost test servers). Trailing slashes and
// paths are removed. Returns an empty string for unusable input.
std::string normalize_instance_url(const std::string& input);

// Host part of an instance URL, for display.
std::string instance_host(const std::string& url);

class Client {
public:
    Client(std::string instance_url, PostToUi post_to_ui);
    ~Client();

    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    const std::string& instance_url() const;

    void get_site(Callback<Site> cb);
    void list_posts(ListingType type,
                    PostSort sort,
                    std::optional<int64_t> community_id,
                    const std::string& page_cursor,
                    int limit,
                    Callback<PostPage> cb);
    void get_post(int64_t post_id, Callback<PostDetail> cb);
    // max_depth limits nesting; with parent_id set, returns that comment's subtree.
    void list_comments(int64_t post_id,
                       CommentSort sort,
                       std::optional<int64_t> parent_id,
                       int max_depth,
                       int page,
                       int limit,
                       Callback<std::vector<Comment>> cb);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace lemmy
