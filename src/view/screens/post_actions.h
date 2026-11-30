/*
 * SPDX-License-Identifier: MIT
 *
 * Voting and saving, shared by the feed and post screens. Each action shows
 * its result at once (optimistic update) through `apply`, then applies the
 * server's version, or the original if the request fails (with a toast).
 * Callers pass `apply` wrapped in BaseScreen::guarded().
 */

#pragma once

#include "host.h"
#include "types.h"

#include <functional>
#include <string>

namespace screen::actions {

using ApplyPost = std::function<void(const lemmy::Post&)>;
using ApplyComment = std::function<void(const lemmy::Comment&)>;

// Toasts and returns false when no one is logged in.
bool require_login(Host& host, const char* what);

// direction: 1 up, -1 down. Voting the same way again clears the vote.
void vote_post(Host& host, const lemmy::Post& post, int direction, ApplyPost apply);
void vote_comment(Host& host, const lemmy::Comment& comment, int direction, ApplyComment apply);
void toggle_save_post(Host& host, const lemmy::Post& post, ApplyPost apply);
void toggle_save_comment(Host& host, const lemmy::Comment& comment, ApplyComment apply);

// "▲123", colored for the user's own vote when `recolor` is set (for labels
// with lv_label_set_recolor enabled).
std::string score_text(int64_t score, int my_vote, bool recolor);
// Makes text safe for labels with recolor enabled ('#' starts a color).
std::string escape_recolor(const std::string& text);

} // namespace screen::actions
