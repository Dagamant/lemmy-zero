/*
 * SPDX-License-Identifier: MIT
 *
 * Asynchronous Lemmy API client.
 *
 * Every call runs on a worker thread and delivers its result back on the LVGL
 * thread (via lv_async_call), so view models can update subjects directly in
 * the callback. Not yet wired into the build (milestone M1).
 */

#pragma once

#include "types.h"

#include <functional>
#include <memory>
#include <string>
#include <variant>

namespace lemmy {

struct Error {
    int http_status{};          // 0 for transport errors
    std::string code;           // Lemmy error code, e.g. "incorrect_login"
    std::string message;        // human-readable, short enough for a toast
};

template <typename T>
using Result = std::variant<T, Error>;

template <typename T>
using Callback = std::function<void(Result<T>)>;

struct Empty {};

class Client {
public:
    // instance: host name such as "lemmy.world" (https is implied).
    explicit Client(std::string instance);
    ~Client();

    void set_token(std::string jwt);   // empty = anonymous
    const std::string& instance() const;
    bool logged_in() const;

    // M1 — read-only browsing
    void get_site(Callback<Site> cb);
    void list_posts(ListingType type, PostSort sort, std::optional<int64_t> community_id,
                    const std::string& page_cursor, int limit, Callback<PostPage> cb);
    void get_post(int64_t post_id, Callback<Post> cb);
    void list_comments(int64_t post_id, CommentSort sort, std::optional<int64_t> parent_id,
                       int max_depth, int page, Callback<std::vector<Comment>> cb);
    void get_community(const std::string& name, Callback<Community> cb);

    // M2 — account and interaction
    void login(const std::string& user, const std::string& password,
               const std::string& totp, Callback<std::string /*jwt*/> cb);
    void vote_post(int64_t post_id, int score, Callback<Post> cb);
    void vote_comment(int64_t comment_id, int score, Callback<Comment> cb);
    void save_post(int64_t post_id, bool save, Callback<Post> cb);
    void save_comment(int64_t comment_id, bool save, Callback<Comment> cb);
    void follow_community(int64_t community_id, bool follow, Callback<Community> cb);
    void mark_post_read(int64_t post_id, bool read, Callback<Empty> cb);
    void hide_post(int64_t post_id, bool hide, Callback<Empty> cb);

    // M3 — writing
    void create_comment(int64_t post_id, std::optional<int64_t> parent_id,
                        const std::string& content, Callback<Comment> cb);
    void edit_comment(int64_t comment_id, const std::string& content, Callback<Comment> cb);
    void delete_comment(int64_t comment_id, bool deleted, Callback<Comment> cb);
    void create_post(int64_t community_id, const std::string& title, const std::string& url,
                     const std::string& body, bool nsfw, Callback<Post> cb);

    // M4 — inbox
    void unread_count(Callback<UnreadCounts> cb);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace lemmy
