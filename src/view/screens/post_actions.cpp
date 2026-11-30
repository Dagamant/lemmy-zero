/*
 * SPDX-License-Identifier: MIT
 */

#include "post_actions.h"

#include "styles.h"
#include "text.h"

#include <cstdio>

namespace screen::actions {
namespace {

// Score changes for moving from vote `from` to vote `to`.
void apply_vote_counts(int from, int to, int64_t& score, int64_t* upvotes, int64_t* downvotes) {
    score += to - from;
    if (upvotes) *upvotes += (to == 1) - (from == 1);
    if (downvotes) *downvotes += (to == -1) - (from == -1);
}

bool check_vote(Host& host, int direction) {
    if (!require_login(host, "vote")) return false;
    if (direction < 0 && !host.site().downvotes_enabled) {
        host.toast("Downvotes are turned off on this instance", ToastKind::Warning);
        return false;
    }
    return host.client() != nullptr;
}

std::string hex(lv_color_t color) {
    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), "%06x", static_cast<unsigned>(lv_color_to_u32(color) & 0xFFFFFF));
    return buffer;
}

} // namespace

bool require_login(Host& host, const char* what) {
    if (host.logged_in()) return true;
    host.toast(std::string("Log in to ") + what + " (press a)", ToastKind::Info);
    return false;
}

void vote_post(Host& host, const lemmy::Post& post, int direction, ApplyPost apply) {
    if (!check_vote(host, direction)) return;
    const int vote = post.my_vote == direction ? 0 : direction;
    lemmy::Post updated = post;
    apply_vote_counts(post.my_vote, vote, updated.score, &updated.upvotes, &updated.downvotes);
    updated.my_vote = vote;
    apply(updated);
    host.client()->vote_post(post.id, vote, [&host, original = post, apply](lemmy::Result<lemmy::Post> result) {
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            apply(original);
            host.toast("Vote failed: " + error->message, ToastKind::Error);
            return;
        }
        auto server = std::get<lemmy::Post>(result);
        if (server.id == original.id) apply(server);
    });
}

void vote_comment(Host& host, const lemmy::Comment& comment, int direction, ApplyComment apply) {
    if (!check_vote(host, direction)) return;
    const int vote = comment.my_vote == direction ? 0 : direction;
    lemmy::Comment updated = comment;
    apply_vote_counts(comment.my_vote, vote, updated.score, nullptr, nullptr);
    updated.my_vote = vote;
    apply(updated);
    host.client()->vote_comment(comment.id, vote,
                                [&host, original = comment, apply](lemmy::Result<lemmy::Comment> result) {
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            apply(original);
            host.toast("Vote failed: " + error->message, ToastKind::Error);
            return;
        }
        auto server = std::get<lemmy::Comment>(result);
        if (server.id == original.id) apply(server);
    });
}

void toggle_save_post(Host& host, const lemmy::Post& post, ApplyPost apply) {
    if (!require_login(host, "save posts") || !host.client()) return;
    lemmy::Post updated = post;
    updated.saved = !post.saved;
    apply(updated);
    host.client()->save_post(post.id, updated.saved,
                             [&host, original = post, apply](lemmy::Result<lemmy::Post> result) {
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            apply(original);
            host.toast("Couldn't save: " + error->message, ToastKind::Error);
            return;
        }
        auto server = std::get<lemmy::Post>(result);
        if (server.id == original.id) apply(server);
        host.toast(server.saved ? "Saved" : "Removed from saved", ToastKind::Success);
    });
}

void toggle_save_comment(Host& host, const lemmy::Comment& comment, ApplyComment apply) {
    if (!require_login(host, "save comments") || !host.client()) return;
    lemmy::Comment updated = comment;
    updated.saved = !comment.saved;
    apply(updated);
    host.client()->save_comment(comment.id, updated.saved,
                                [&host, original = comment, apply](lemmy::Result<lemmy::Comment> result) {
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            apply(original);
            host.toast("Couldn't save: " + error->message, ToastKind::Error);
            return;
        }
        auto server = std::get<lemmy::Comment>(result);
        if (server.id == original.id) apply(server);
        host.toast(server.saved ? "Comment saved" : "Comment removed from saved", ToastKind::Success);
    });
}

std::string score_text(int64_t score, int my_vote, bool recolor) {
    const std::string number = lemmy::text::compact_number(score);
    if (my_vote == 0 || !recolor) {
        return (my_vote < 0 ? "▼" : "▲") + number;
    }
    const auto& colors = view::Styles::get().colors();
    if (my_vote > 0) return "#" + hex(colors.primary) + " ▲" + number + "#";
    return "#" + hex(colors.error) + " ▼" + number + "#";
}

std::string escape_recolor(const std::string& text) {
    // LVGL has no escape for '#' in recolored text; use the full-width sign.
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c == '#') out += "＃";
        else out.push_back(c);
    }
    return out;
}

} // namespace screen::actions
