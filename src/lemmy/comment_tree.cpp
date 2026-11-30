/*
 * SPDX-License-Identifier: MIT
 */

#include "comment_tree.h"

namespace lemmy {

void CommentTree::add(std::vector<Comment> comments) {
    // Reserve first so pointers handed out by rows() stay valid until the next add().
    comments_.reserve(comments_.size() + comments.size());
    for (auto& comment : comments) {
        if (index_.count(comment.id)) continue;
        const size_t position = comments_.size();
        index_[comment.id] = position;
        comments_.push_back(std::move(comment));
    }

    // Rebuild the parent -> children links. Children whose parent is not
    // loaded (shouldn't happen with max_depth) are treated as roots.
    children_.clear();
    roots_.clear();
    for (size_t i = 0; i < comments_.size(); ++i) {
        const auto parent = comments_[i].parent_id();
        if (parent && index_.count(*parent)) {
            children_[*parent].push_back(i);
        } else {
            roots_.push_back(i);
        }
    }
}

void CommentTree::clear() {
    comments_.clear();
    index_.clear();
    children_.clear();
    roots_.clear();
    collapsed_.clear();
}

size_t CommentTree::top_level_count() const {
    size_t count = 0;
    for (auto i : roots_) {
        if (comments_[i].depth() == 0) ++count;
    }
    return count;
}

void CommentTree::toggle_collapsed(int64_t comment_id) {
    if (!collapsed_.erase(comment_id)) collapsed_.insert(comment_id);
}

bool CommentTree::is_collapsed(int64_t comment_id) const {
    return collapsed_.count(comment_id) != 0;
}

const Comment* CommentTree::find(int64_t comment_id) const {
    auto it = index_.find(comment_id);
    return it == index_.end() ? nullptr : &comments_[it->second];
}

int64_t CommentTree::loaded_descendants(int64_t comment_id) const {
    auto it = children_.find(comment_id);
    if (it == children_.end()) return 0;
    int64_t total = 0;
    for (auto i : it->second) total += 1 + loaded_descendants(comments_[i].id);
    return total;
}

void CommentTree::append_rows(const Comment& comment, std::vector<CommentRow>& out) const {
    const bool collapsed = is_collapsed(comment.id);
    CommentRow row;
    row.kind = CommentRow::Kind::Comment;
    row.comment = &comment;
    row.depth = comment.depth();
    row.collapsed = collapsed;
    row.hidden_replies = collapsed ? comment.child_count : 0;
    out.push_back(row);
    if (collapsed) return;

    auto it = children_.find(comment.id);
    if (it != children_.end()) {
        for (auto i : it->second) append_rows(comments_[i], out);
    }

    // child_count counts all descendants on Lemmy 0.19.
    const auto missing = comment.child_count - loaded_descendants(comment.id);
    if (missing > 0) {
        CommentRow more;
        more.kind = CommentRow::Kind::MoreReplies;
        more.comment = &comment;
        more.depth = comment.depth() + 1;
        more.hidden_replies = missing;
        out.push_back(more);
    }
}

std::vector<CommentRow> CommentTree::rows() const {
    std::vector<CommentRow> out;
    out.reserve(comments_.size());
    for (auto i : roots_) append_rows(comments_[i], out);
    return out;
}

bool CommentTree::update(const Comment& comment) {
    auto it = index_.find(comment.id);
    if (it == index_.end()) return false;
    auto& stored = comments_[it->second];
    const auto path = stored.path;
    stored = comment;
    stored.path = path;  // keep the tree shape the rows were built from
    return true;
}

} // namespace lemmy
