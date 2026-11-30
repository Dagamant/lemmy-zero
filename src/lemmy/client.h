/*
 * SPDX-License-Identifier: MIT
 *
 * Asynchronous Lemmy v3 API client.
 *
 * Requests run one at a time on a worker thread. Each result is handed to the
 * `post_to_ui` function given to the constructor, which must run it on the UI
 * thread (see app::UiDispatcher). Callbacks therefore never race with LVGL.
 *
 * Once set_auth() has a token, every request is sent with it
 * (Authorization: Bearer). See docs/LEMMY_API.md.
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

// The app version (from CMake), e.g. "0.6.0".
const char* app_version();

// Host part of an instance URL, for display.
std::string instance_host(const std::string& url);

class Client {
public:
    Client(std::string instance_url, PostToUi post_to_ui);
    ~Client();

    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    const std::string& instance_url() const;

    // Token used for requests queued after this call; empty logs out.
    void set_auth(const std::string& jwt);
    bool has_auth() const;

    void get_site(Callback<Site> cb);
    // Lemmy errors to expect: incorrect_login, missing_totp_token,
    // incorrect_totp_token, email_not_verified, registration_application_pending.
    void login(const std::string& username_or_email,
               const std::string& password,
               const std::string& totp,
               Callback<LoginResponse> cb);
    // Invalidates a login token on the server, in the background and best
    // effort (the app forgets the token either way).
    static void revoke_token(const std::string& instance_url, const std::string& jwt);

    void list_posts(const PostQuery& query, Callback<PostPage> cb);
    void get_post(int64_t post_id, Callback<PostDetail> cb);
    // max_depth limits nesting; with parent_id set, returns that comment's subtree.
    void list_comments(int64_t post_id,
                       CommentSort sort,
                       std::optional<int64_t> parent_id,
                       int max_depth,
                       int page,
                       int limit,
                       Callback<std::vector<Comment>> cb);

    // score: 1 up, -1 down, 0 clears. Results carry the updated counts.
    void vote_post(int64_t post_id, int score, Callback<Post> cb);
    void vote_comment(int64_t comment_id, int score, Callback<Comment> cb);
    void save_post(int64_t post_id, bool save, Callback<Post> cb);
    void save_comment(int64_t comment_id, bool save, Callback<Comment> cb);
    void follow_community(int64_t community_id, bool follow, Callback<Community> cb);
    void mark_post_read(int64_t post_id, bool read, Callback<bool> cb);
    // Lemmy 0.19.4+.
    void hide_post(int64_t post_id, bool hide, Callback<bool> cb);
    // Writing. parent_id empty = top-level comment on the post.
    void create_comment(int64_t post_id, std::optional<int64_t> parent_id, const std::string& content,
                        Callback<Comment> cb);
    void edit_comment(int64_t comment_id, const std::string& content, Callback<Comment> cb);
    void delete_comment(int64_t comment_id, bool deleted, Callback<Comment> cb);
    void create_post(const PostDraft& draft, Callback<Post> cb);
    void edit_post(int64_t post_id, const PostDraft& draft, Callback<Post> cb);
    void delete_post(int64_t post_id, bool deleted, Callback<Post> cb);
    // Uploads a local image file to the instance's pict-rs (Lemmy 0.19).
    void upload_image(const std::string& path, Callback<UploadedImage> cb);

    // Inbox (M4). Newest first; page from 1.
    void list_replies(int page, int limit, bool unread_only, Callback<std::vector<InboxItem>> cb);
    void list_mentions(int page, int limit, bool unread_only, Callback<std::vector<InboxItem>> cb);
    // Sent and received messages.
    void list_private_messages(int page, int limit, bool unread_only, Callback<std::vector<InboxItem>> cb);
    void unread_count(Callback<UnreadCounts> cb);
    // Marks one inbox item read or unread, by its kind.
    void mark_inbox_read(const InboxItem& item, bool read, Callback<bool> cb);
    void mark_all_read(Callback<bool> cb);
    void send_private_message(int64_t recipient_id, const std::string& content, Callback<InboxItem> cb);

    // Search (M5): one result type at a time, best matches first. Pass a
    // community id to search inside one community (posts and comments).
    void search(const std::string& query, SearchType type, std::optional<int64_t> community_id, int page,
                int limit, Callback<SearchResults> cb);

    // Blocks (M5). Blocked people's and communities' content is left out
    // of feeds by the server.
    void block_person(int64_t person_id, bool block, Callback<bool> cb);
    void block_community(int64_t community_id, bool block, Callback<bool> cb);
    void block_instance(int64_t instance_id, bool block, Callback<bool> cb);

    // A person's profile with one page (from 1) of their newest posts and comments.
    void get_person(int64_t person_id, int page, int limit, Callback<PersonDetails> cb);
    void get_community(int64_t community_id, Callback<CommunityDetails> cb);

    // The logged-in user's subscriptions, one page at a time (page from 1).
    void list_subscriptions(int page, int limit, Callback<std::vector<Community>> cb);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace lemmy
