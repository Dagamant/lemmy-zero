/*
 * SPDX-License-Identifier: MIT
 *
 * Turns the flat comment list from /comment/list into display order, and
 * tracks collapsed threads and where more replies can be loaded.
 */

#pragma once

#include "types.h"

#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace lemmy {

struct CommentRow {
    enum class Kind { Comment, MoreReplies };

    Kind kind{Kind::Comment};
    const Comment* comment{nullptr};  // for MoreReplies: the parent comment
    int depth{};
    int64_t hidden_replies{};         // replies hidden by collapsing, or not loaded yet
    bool collapsed{};
};

class CommentTree {
public:
    // Adds comments from a response. Duplicates (by id) are ignored, so a
    // subtree fetched with parent_id can be merged in safely.
    void add(std::vector<Comment> comments);
    void clear();

    bool empty() const { return comments_.empty(); }
    size_t size() const { return comments_.size(); }
    size_t top_level_count() const;

    void toggle_collapsed(int64_t comment_id);
    bool is_collapsed(int64_t comment_id) const;

    // Depth-first display order, children in the order the server returned
    // them. A collapsed comment's descendants are omitted. A MoreReplies row
    // follows any comment whose child_count exceeds the replies loaded.
    std::vector<CommentRow> rows() const;

    const Comment* find(int64_t comment_id) const;
    // Replaces a stored comment's data (e.g. after a vote). Returns false if
    // the comment isn't in the tree.
    bool update(const Comment& comment);

private:
    int64_t loaded_descendants(int64_t comment_id) const;
    void append_rows(const Comment& comment, std::vector<CommentRow>& out) const;

    std::vector<Comment> comments_;                       // arrival order
    std::unordered_map<int64_t, size_t> index_;          // id -> comments_ index
    std::unordered_map<int64_t, std::vector<size_t>> children_;
    std::vector<size_t> roots_;
    std::unordered_set<int64_t> collapsed_;
};

} // namespace lemmy
