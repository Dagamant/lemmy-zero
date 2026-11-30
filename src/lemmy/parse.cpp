/*
 * SPDX-License-Identifier: MIT
 */

#include "parse.h"

#include <nlohmann/json.hpp>

#include <stdexcept>

namespace lemmy::parse {
namespace {

using json = nlohmann::json;

std::string str(const json& obj, const char* key) {
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_string()) return {};
    return it->get<std::string>();
}

int64_t num(const json& obj, const char* key) {
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_number()) return 0;
    return it->get<int64_t>();
}

bool flag(const json& obj, const char* key) {
    auto it = obj.find(key);
    return it != obj.end() && it->is_boolean() && it->get<bool>();
}

const json& child(const json& obj, const char* key) {
    static const json empty = json::object();
    auto it = obj.find(key);
    return (it != obj.end() && it->is_object()) ? *it : empty;
}

Person person(const json& j) {
    Person p;
    p.id = num(j, "id");
    p.name = str(j, "name");
    p.display_name = str(j, "display_name");
    p.actor_id = str(j, "actor_id");
    p.local = flag(j, "local");
    p.bot = flag(j, "bot_account");
    return p;
}

SubscribedState subscribed(const json& view) {
    const auto value = str(view, "subscribed");
    if (value == "Subscribed") return SubscribedState::Subscribed;
    if (value == "Pending") return SubscribedState::Pending;
    return SubscribedState::NotSubscribed;
}

Community community(const json& j) {
    Community c;
    c.id = num(j, "id");
    c.name = str(j, "name");
    c.title = str(j, "title");
    c.actor_id = str(j, "actor_id");
    c.description = str(j, "description");
    c.local = flag(j, "local");
    c.nsfw = flag(j, "nsfw");
    return c;
}

// PostView: { post, creator, community, counts, subscribed, saved, read, my_vote, unread_comments }
Post post_view(const json& view) {
    const auto& p = child(view, "post");
    const auto& counts = child(view, "counts");
    Post out;
    out.id = num(p, "id");
    out.name = str(p, "name");
    out.url = str(p, "url");
    out.body = str(p, "body");
    out.thumbnail_url = str(p, "thumbnail_url");
    out.published = str(p, "published");
    out.nsfw = flag(p, "nsfw");
    out.locked = flag(p, "locked");
    out.featured = flag(p, "featured_community") || flag(p, "featured_local");
    out.deleted = flag(p, "deleted");
    out.removed = flag(p, "removed");
    out.creator = person(child(view, "creator"));
    out.community = community(child(view, "community"));
    out.community.subscribed = subscribed(view);
    out.score = num(counts, "score");
    out.upvotes = num(counts, "upvotes");
    out.downvotes = num(counts, "downvotes");
    out.comments = num(counts, "comments");
    out.unread_comments = num(view, "unread_comments");
    out.my_vote = static_cast<int>(num(view, "my_vote"));
    out.saved = flag(view, "saved");
    out.read = flag(view, "read");
    return out;
}

// CommentView: { comment, creator, post, community, counts, saved, my_vote }
Comment comment_view(const json& view) {
    const auto& c = child(view, "comment");
    const auto& counts = child(view, "counts");
    Comment out;
    out.id = num(c, "id");
    out.post_id = num(c, "post_id");
    out.path = str(c, "path");
    out.content = str(c, "content");
    out.published = str(c, "published");
    out.deleted = flag(c, "deleted");
    out.removed = flag(c, "removed");
    out.distinguished = flag(c, "distinguished");
    out.creator = person(child(view, "creator"));
    out.score = num(counts, "score");
    out.child_count = num(counts, "child_count");
    out.my_vote = static_cast<int>(num(view, "my_vote"));
    out.saved = flag(view, "saved");
    return out;
}

} // namespace

Site site(const std::string& body) {
    const auto j = json::parse(body);
    const auto& site_view = child(j, "site_view");
    Site out;
    out.name = str(child(site_view, "site"), "name");
    out.description = str(child(site_view, "site"), "description");
    out.downvotes_enabled = !child(site_view, "local_site").contains("enable_downvotes") ||
                            flag(child(site_view, "local_site"), "enable_downvotes");
    out.version = str(j, "version");
    out.logged_in = j.contains("my_user") && j["my_user"].is_object();
    if (out.logged_in) {
        const auto& my_user = j["my_user"];
        out.me = person(child(child(my_user, "local_user_view"), "person"));
        if (auto it = my_user.find("follows"); it != my_user.end() && it->is_array()) {
            for (const auto& follow : *it) {
                auto c = community(child(follow, "community"));
                c.subscribed = SubscribedState::Subscribed;
                out.follows.push_back(std::move(c));
            }
        }
    }
    return out;
}

PostPage post_list(const std::string& body) {
    const auto j = json::parse(body);
    PostPage page;
    if (auto it = j.find("posts"); it != j.end() && it->is_array()) {
        for (const auto& view : *it) page.posts.push_back(post_view(view));
    }
    page.next_page = str(j, "next_page");
    return page;
}

PostDetail post_detail(const std::string& body) {
    const auto j = json::parse(body);
    PostDetail detail;
    detail.post = post_view(child(j, "post_view"));
    const auto& community_view = child(j, "community_view");
    detail.community = community(child(community_view, "community"));
    detail.community.subscribers = num(child(community_view, "counts"), "subscribers");
    detail.community.subscribed = subscribed(community_view);
    return detail;
}

std::vector<Comment> comment_list(const std::string& body) {
    const auto j = json::parse(body);
    std::vector<Comment> out;
    if (auto it = j.find("comments"); it != j.end() && it->is_array()) {
        for (const auto& view : *it) out.push_back(comment_view(view));
    }
    return out;
}

LoginResponse login(const std::string& body) {
    const auto j = json::parse(body);
    LoginResponse out;
    out.jwt = str(j, "jwt");
    out.registration_created = flag(j, "registration_created");
    out.verify_email_sent = flag(j, "verify_email_sent");
    return out;
}

Post post_response(const std::string& body) {
    return post_view(child(json::parse(body), "post_view"));
}

Comment comment_response(const std::string& body) {
    return comment_view(child(json::parse(body), "comment_view"));
}

namespace {
Community community_from_view(const json& view) {
    auto c = community(child(view, "community"));
    c.subscribers = num(child(view, "counts"), "subscribers");
    c.subscribed = subscribed(view);
    return c;
}
} // namespace

Community community_response(const std::string& body) {
    return community_from_view(child(json::parse(body), "community_view"));
}

std::vector<Community> community_list(const std::string& body) {
    const auto j = json::parse(body);
    std::vector<Community> out;
    if (auto it = j.find("communities"); it != j.end() && it->is_array()) {
        for (const auto& view : *it) out.push_back(community_from_view(view));
    }
    return out;
}

UploadedImage upload(const std::string& body, const std::string& instance_url) {
    const auto j = json::parse(body);
    UploadedImage out;
    auto files = j.find("files");
    if (str(j, "msg") != "ok" || files == j.end() || !files->is_array() || files->empty()) {
        throw std::runtime_error("upload failed: " + str(j, "msg"));
    }
    const auto& file = (*files)[0];
    std::string base = instance_url;
    while (!base.empty() && base.back() == '/') base.pop_back();
    out.url = base + "/pictrs/image/" + str(file, "file");
    out.delete_token = str(file, "delete_token");
    return out;
}

std::string error_code(const std::string& body) {
    const auto j = json::parse(body, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return {};
    auto code = str(j, "error");
    // pict-rs answers {"msg": "..."} instead.
    if (code.empty() && str(j, "msg") != "ok") code = str(j, "msg");
    return code;
}

} // namespace lemmy::parse
