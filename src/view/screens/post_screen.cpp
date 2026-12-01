/*
 * SPDX-License-Identifier: MIT
 */

#include "post_screen.h"

#include "styles.h"
#include "image.h"
#include "image_box.h"
#include "image_screen.h"
#include "community_info_screen.h"
#include "conversation_screen.h"
#include "post_composer_screen.h"
#include "profile_screen.h"
#include "reader_screen.h"
#include "text_composer_screen.h"
#include "text.h"

#include <algorithm>
#include <functional>

namespace screen {
namespace {

constexpr int kMaxDepth = 6;
constexpr int kCommentPageSize = 50;
constexpr int kIndentPx = 7;
constexpr int kMaxIndentLevels = 6;
constexpr size_t kRenderBatch = 25;
constexpr int kRenderAhead = 6;

// Thread guide colors, cycling by depth.
constexpr uint32_t kDepthColors[] = {0x5e81ac, 0xa3be8c, 0xd08770, 0xb48ead, 0xebcb8b, 0x88c0d0};

lv_obj_t* add_label(lv_obj_t* parent, const std::string& text, const lv_font_t* font,
                    lv_style_t* style, bool wrap = true) {
    auto* label = lv_label_create(parent);
    lv_label_set_text(label, text.c_str());
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, wrap ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_add_style(label, style, 0);
    if (!wrap) lv_obj_set_height(label, lv_font_get_line_height(font));
    return label;
}

constexpr int kInlineImageHeight = 110;
constexpr int kInlineImageRequest = 640;

// Uses LVGL recoloring to highlight the user's vote.
std::string comment_header(const lemmy::Comment& comment, const lemmy::CommentRow& row,
                           const lemmy::Post& post) {
    std::string header = actions::escape_recolor(comment.creator.handle());
    if (comment.creator.id == post.creator.id) header += " (OP)";
    if (comment.creator.bot) header += " [bot]";
    if (comment.saved) header += " ★";
    header += " · " + actions::score_text(comment.score, comment.my_vote, true);
    header += " · " + lemmy::text::format_age(comment.published);
    if (row.collapsed) {
        header += row.hidden_replies > 0
                      ? " · [+" + std::to_string(row.hidden_replies) + "]"
                      : " · [+]";
    }
    return header;
}

std::string comment_body(const lemmy::Comment& comment) {
    if (comment.removed) return "[removed by moderator]";
    if (comment.deleted) return "[deleted by author]";
    return lemmy::text::markdown_to_plain(comment.content);
}

} // namespace

PostScreen::PostScreen(Host& host,
                       viewmodel::BaseViewModel& view_model,
                       app::AssetManager& assets,
                       lemmy::Post post,
                       actions::ApplyPost on_post_changed,
                       std::optional<lemmy::Comment> focus)
    : BaseScreen(host, view_model, assets),
      post_(std::move(post)),
      on_post_changed_(std::move(on_post_changed)),
      sort_(view_model.settings().comment_sort) {
    if (focus) {
        context_root_ = focus->root_id();
        focus_id_ = focus->id;
        focus_depth_ = focus->depth();
        focus_pending_ = true;
    }
    init();
}

std::unique_ptr<PostScreen> PostScreen::for_comment(Host& host,
                                                    viewmodel::BaseViewModel& view_model,
                                                    app::AssetManager& assets,
                                                    lemmy::Post post,
                                                    const lemmy::Comment& focus) {
    return std::make_unique<PostScreen>(host, view_model, assets, std::move(post), nullptr, focus);
}

std::string PostScreen::title() const {
    return post_.community.handle() + " · " + lemmy::text::compact_number(post_.comments) +
           " comments";
}

std::vector<view::widgets::HelpRow> PostScreen::help_rows() const {
    return {
        {"f x  Space b", "Move, page down / up"},
        {"Enter / c", "Open image, collapse, more replies"},
        {"u  d", "Upvote / downvote"},
        {"s  r", "Save / reply"},
        {"m", "More: reply, edit, delete, profile, message"},
        {"h", "Community info"},
        {"e", "Collapse / expand thread"},
        {"l", "Open a link in reader view"},
        {"p  o", "View image / sort comments"},
        {"g  t", "Refresh / light-dark"},
        {"Esc / z", "Back"},
    };
}

void PostScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectableList>(content);
    list_->set_on_selection_changed([this](int index) {
        if (rendered_ < all_rows_.size() &&
            index + kRenderAhead >= static_cast<int>(list_->count())) {
            render_more(kRenderBatch);
        }
        // Reaching the "load more" row fetches it without an extra key press.
        if (index <= 0 || index - 1 >= static_cast<int>(rows_.size())) return;
        if (rows_[static_cast<size_t>(index - 1)].kind == Row::Kind::LoadMore) load_comment_page();
    });
    set_footer("f/x move  u/d vote  r reply  m more  z back  ? keys");
    build_header();
    list_->select(0);
    reload_comments();
}

void PostScreen::build_header() {
    auto& styles = view::Styles::get();
    auto* item = list_->add_item();
    lv_obj_set_style_pad_row(item, 2, 0);

    std::string flags;
    if (post_.featured) flags += "Pinned ";
    if (post_.nsfw) flags += "NSFW ";
    if (post_.locked) flags += "Locked ";
    if (!flags.empty()) add_label(item, flags, styles.fonts().meta_bold, styles.warning());

    add_label(item, lemmy::text::single_line(lemmy::text::markdown_to_plain(post_.name)),
              styles.fonts().title, styles.text());

    if (!post_image_urls(post_, kInlineImageRequest).empty()) {
        lv_obj_update_layout(item);
        const int width = lv_obj_get_content_width(item);
        const bool hide_image = post_.nsfw && view_model().settings().nsfw != model::NsfwMode::Show;
        image_box_ = view::widgets::image_box_create(item, width, hide_image ? 36 : 60);
        if (hide_image) {
            view::widgets::image_box_set_message(image_box_, "NSFW image · Enter to show");
        } else {
            load_inline_image();
        }
    }

    std::string meta = post_.creator.handle() + " in " + post_.community.handle() + " · " +
                       lemmy::text::format_age(post_.published);
    add_label(item, meta, styles.fonts().meta, styles.muted());

    stats_label_ = add_label(item, post_stats(), styles.fonts().meta, styles.muted());
    lv_label_set_recolor(stats_label_, true);

    if (!post_.url.empty()) {
        add_label(item, post_.url, styles.fonts().meta, styles.accent());
    }
    if (!post_.body.empty()) {
        auto* body = add_label(item, lemmy::text::markdown_to_plain(post_.body),
                               styles.fonts().body, styles.text());
        lv_obj_set_style_pad_top(body, 3, 0);
    }
}

void PostScreen::load_inline_image() {
    if (!image_box_) return;
    image_requested_ = true;
    lv_obj_update_layout(image_box_);
    view::widgets::ImageBoxOptions options;
    options.fit = lemmy::image::Fit::Contain;
    options.shrink_to_image = true;
    options.decode_width = lv_obj_get_width(image_box_) - 2;
    options.decode_height = kInlineImageHeight;
    // The header grows when the image arrives; keep a selected comment in view.
    options.on_loaded = guarded([this](lv_obj_t*) {
        if (list_->selected() > 0) list_->reveal_selected();
    });
    view::widgets::image_box_set_message(image_box_, "Loading image…");
    view::widgets::image_box_load(image_box_, host().images(), post_image_urls(post_, kInlineImageRequest),
                                  options);
}

void PostScreen::open_image() {
    if (!image_box_) return;
    if (!image_requested_) {
        load_inline_image();
        return;
    }
    host().push(ImageScreen::for_post(host(), view_model(), assets(), post_));
}

std::string PostScreen::post_stats() const {
    std::string stats = actions::score_text(post_.score, post_.my_vote, true) + " (" +
                        lemmy::text::compact_number(post_.upvotes) + " up, " +
                        lemmy::text::compact_number(post_.downvotes) + " down) · " +
                        lemmy::text::compact_number(post_.comments) + " comments";
    if (post_.saved) stats += " · ★ Saved";
    return stats;
}

void PostScreen::apply_post(const lemmy::Post& post) {
    if (post.id != post_.id) return;
    const bool read = post_.read || post.read;
    post_ = post;
    post_.read = read;
    if (stats_label_) lv_label_set_text(stats_label_, post_stats().c_str());
    if (on_post_changed_) on_post_changed_(post_);
}

void PostScreen::apply_comment(const lemmy::Comment& comment) {
    if (!tree_.update(comment)) return;
    for (size_t i = 0; i < rows_.size() && i < rendered_; ++i) {
        if (rows_[i].kind != Row::Kind::Comment || rows_[i].comment_id != comment.id || !rows_[i].header) continue;
        // The matching display row carries collapse state for the header.
        for (const auto& row : all_rows_) {
            if (row.kind == lemmy::CommentRow::Kind::Comment && row.comment->id == comment.id) {
                lv_label_set_text(rows_[i].header, comment_header(*row.comment, row, post_).c_str());
                break;
            }
        }
    }
}

void PostScreen::vote_selected(int direction) {
    const int selected = list_->selected();
    if (selected == 0) {
        actions::vote_post(host(), post_, direction, guarded([this](const lemmy::Post& post) { apply_post(post); }));
        return;
    }
    const int index = selected - 1;
    if (index < 0 || index >= static_cast<int>(rows_.size()) || rows_[index].kind != Row::Kind::Comment) return;
    if (const auto* comment = tree_.find(rows_[index].comment_id)) {
        actions::vote_comment(host(), *comment, direction,
                              guarded([this](const lemmy::Comment& c) { apply_comment(c); }));
    }
}

void PostScreen::save_selected() {
    const int selected = list_->selected();
    if (selected == 0) {
        actions::toggle_save_post(host(), post_, guarded([this](const lemmy::Post& post) { apply_post(post); }));
        return;
    }
    const int index = selected - 1;
    if (index < 0 || index >= static_cast<int>(rows_.size()) || rows_[index].kind != Row::Kind::Comment) return;
    if (const auto* comment = tree_.find(rows_[index].comment_id)) {
        actions::toggle_save_comment(host(), *comment,
                                     guarded([this](const lemmy::Comment& c) { apply_comment(c); }));
    }
}

const lemmy::Comment* PostScreen::selected_comment() const {
    const int index = list_->selected() - 1;
    if (index < 0 || index >= static_cast<int>(rows_.size())) return nullptr;
    const auto& row = rows_[static_cast<size_t>(index)];
    if (row.kind != Row::Kind::Comment) return nullptr;
    return tree_.find(row.comment_id);
}

void PostScreen::reply_to_selected() {
    if (!actions::require_login(host(), "reply")) return;
    if (post_.locked) {
        host().toast("This post is locked", ToastKind::Warning);
        return;
    }
    const auto* parent = selected_comment();
    if (list_->selected() != 0 && !parent) return;

    TextComposerScreen::Options options;
    std::optional<int64_t> parent_id;
    if (parent) {
        parent_id = parent->id;
        options.title = "Reply to " + parent->creator.handle();
        options.context = lemmy::text::single_line(comment_body(*parent));
    } else {
        options.title = "Comment on post";
        options.context = lemmy::text::single_line(lemmy::text::markdown_to_plain(post_.name));
    }
    options.placeholder = "Write your reply (Markdown)";
    // The composer sits on top of this screen, so `this` outlives it.
    options.submit = [this, parent_id](const std::string& text, TextComposerScreen::Done done) {
        auto* client = host().client();
        if (!client) return;
        client->create_comment(post_.id, parent_id, text,
                               guarded([this, done](lemmy::Result<lemmy::Comment> result) {
            if (auto* error = std::get_if<lemmy::Error>(&result)) {
                done(error);
                return;
            }
            const auto comment = std::get<lemmy::Comment>(result);
            tree_.add({comment});
            post_.comments += 1;
            refresh_title();
            if (stats_label_) lv_label_set_text(stats_label_, post_stats().c_str());
            if (on_post_changed_) on_post_changed_(post_);
            message_.clear();
            rebuild_rows(comment.id);
            host().toast("Comment posted", ToastKind::Success);
            done(nullptr);
        }));
    };
    host().push(std::make_unique<TextComposerScreen>(host(), view_model(), assets(), std::move(options)));
}

void PostScreen::edit_comment(const lemmy::Comment& comment) {
    TextComposerScreen::Options options;
    options.title = "Edit comment";
    options.initial_text = comment.content;
    options.action = "Save";
    const int64_t id = comment.id;
    options.submit = [this, id](const std::string& text, TextComposerScreen::Done done) {
        host().client()->edit_comment(id, text, guarded([this, done](lemmy::Result<lemmy::Comment> result) {
            if (auto* error = std::get_if<lemmy::Error>(&result)) {
                done(error);
                return;
            }
            const auto updated = std::get<lemmy::Comment>(result);
            tree_.update(updated);
            rebuild_rows(updated.id);
            host().toast("Comment updated", ToastKind::Success);
            done(nullptr);
        }));
    };
    host().push(std::make_unique<TextComposerScreen>(host(), view_model(), assets(), std::move(options)));
}

void PostScreen::delete_comment(const lemmy::Comment& comment) {
    const int64_t id = comment.id;
    picker_.open("Delete this comment?", {"Cancel", "Delete"}, 0, [this, id](int choice) {
        if (choice != 1 || !host().client()) return;
        host().client()->delete_comment(id, true, guarded([this](lemmy::Result<lemmy::Comment> result) {
            if (auto* error = std::get_if<lemmy::Error>(&result)) {
                host().toast("Couldn't delete: " + error->message, ToastKind::Error);
                return;
            }
            const auto updated = std::get<lemmy::Comment>(result);
            tree_.update(updated);
            rebuild_rows(updated.id);
            host().toast("Comment deleted", ToastKind::Success);
        }));
    });
}

void PostScreen::edit_post() {
    host().push(PostComposerScreen::edit(host(), view_model(), assets(), post_,
                                         guarded([this](const lemmy::Post& post) {
                                             apply_post(post);
                                             rebuild_all();
                                         })));
}

void PostScreen::delete_post() {
    picker_.open("Delete this post?", {"Cancel", "Delete"}, 0, [this](int choice) {
        if (choice != 1 || !host().client()) return;
        host().client()->delete_post(post_.id, true, guarded([this](lemmy::Result<lemmy::Post> result) {
            if (auto* error = std::get_if<lemmy::Error>(&result)) {
                host().toast("Couldn't delete: " + error->message, ToastKind::Error);
                return;
            }
            auto post = std::get<lemmy::Post>(result);
            post.deleted = true;
            apply_post(post);
            host().toast("Post deleted", ToastKind::Success);
            host().pop();
        }));
    });
}

void PostScreen::rebuild_all() {
    const auto keep = selected_comment() ? std::optional<int64_t>(selected_comment()->id) : std::nullopt;
    list_->clear();
    rows_.clear();
    image_box_ = nullptr;
    image_requested_ = false;
    stats_label_ = nullptr;
    build_header();
    rebuild_rows(keep);
}

void PostScreen::open_actions_menu() {
    const auto me = host().site().me.id;
    const bool logged_in = host().logged_in();
    const auto* comment = selected_comment();
    const bool on_post = list_->selected() == 0;
    if (!on_post && !comment) return;
    const auto author = on_post ? post_.creator : comment->creator;
    const bool own = logged_in && author.id == me;
    const bool deleted = on_post ? post_.deleted : comment->deleted;
    const auto snapshot = comment ? std::optional<lemmy::Comment>(*comment) : std::nullopt;

    // Labels and actions, built together so they stay in step.
    std::vector<std::string> options;
    std::vector<std::function<void()>> actions;
    auto add = [&options, &actions](std::string label, std::function<void()> action) {
        options.push_back(std::move(label));
        actions.push_back(std::move(action));
    };
    add("Reply", [this] { reply_to_selected(); });
    if (own && !deleted) {
        add(on_post ? "Edit post" : "Edit comment",
            [this, on_post, snapshot] { on_post ? edit_post() : edit_comment(*snapshot); });
        add(on_post ? "Delete post" : "Delete comment",
            [this, on_post, snapshot] { on_post ? delete_post() : delete_comment(*snapshot); });
    }
    add(own ? "My profile" : "Author's profile", [this, author] { open_profile(author); });
    if (logged_in && !own) add("Message author", [this, author] { message_person(author); });
    add("Community info", [this] { open_community_info(); });
    if (logged_in && !own) add("Block " + author.name, [this, author] { block(BlockTarget::Person, author.id, author.handle()); });
    if (logged_in) {
        add("Block community", [this] {
            block(BlockTarget::Community, post_.community.id, post_.community.handle());
        });
        if (!post_.community.local && post_.community.instance_id != 0) {
            const auto host_name = lemmy::instance_host(post_.community.actor_id);
            add("Block instance " + host_name, [this, host_name] {
                block(BlockTarget::Instance, post_.community.instance_id, host_name);
            });
        }
    }

    picker_.open((on_post ? "Post by " : "Comment by ") + author.name, options, 0, [actions](int choice) {
        if (choice >= 0 && choice < static_cast<int>(actions.size())) actions[static_cast<size_t>(choice)]();
    });
}

void PostScreen::block(BlockTarget target, int64_t id, const std::string& name) {
    picker_.open("Block " + name + "?", {"Cancel", "Block"}, 0, [this, target, id, name](int choice) {
        auto* client = host().client();
        if (choice != 1 || !client) return;
        auto done = guarded([this, target, name](lemmy::Result<bool> result) {
            if (auto* error = std::get_if<lemmy::Error>(&result)) {
                host().toast("Couldn't block: " + error->message, ToastKind::Error);
                return;
            }
            host().toast("Blocked " + name, ToastKind::Success);
            // Once the site info has the new block, feeds reload without it.
            host().refresh_site(guarded([this, target] {
                // Nothing left to read here once the community is gone.
                if (target != BlockTarget::Person) host().pop();
            }));
        });
        switch (target) {
            case BlockTarget::Person: client->block_person(id, true, std::move(done)); break;
            case BlockTarget::Community: client->block_community(id, true, std::move(done)); break;
            case BlockTarget::Instance: client->block_instance(id, true, std::move(done)); break;
        }
    });
}

void PostScreen::open_profile(const lemmy::Person& person) {
    host().push(std::make_unique<ProfileScreen>(host(), view_model(), assets(), person));
}

void PostScreen::message_person(const lemmy::Person& person) {
    if (!actions::require_login(host(), "send messages")) return;
    host().push(std::make_unique<ConversationScreen>(host(), view_model(), assets(), person));
}

void PostScreen::open_community_info() {
    host().push(std::make_unique<CommunityInfoScreen>(host(), view_model(), assets(), post_.community));
}

void PostScreen::reload_comments() {
    ++generation_;
    tree_.clear();
    next_page_ = 1;
    has_more_pages_ = false;
    loading_ = false;
    refresh_title();
    message_ = "Loading comments...";
    rebuild_rows(std::nullopt);
    load_comment_page();
}

void PostScreen::load_comment_page() {
    auto* client = host().client();
    if (!client || loading_) return;
    loading_ = true;
    if (next_page_ > 1) {
        // Swap the "load more" row for a loading message.
        has_more_pages_ = false;
        message_ = "Loading more comments...";
        rebuild_rows(list_->selected() > 0 && list_->selected() - 1 < static_cast<int>(rows_.size())
                         ? std::optional<int64_t>(rows_[list_->selected() - 1].comment_id)
                         : std::nullopt);
    }

    const auto generation = generation_;
    const int page = next_page_;
    // A single thread is fetched in one go, deep enough to reach the focus.
    const int max_depth = context_root_ ? std::max(kMaxDepth, focus_depth_ + 2) : kMaxDepth;
    client->list_comments(
        post_.id, sort_, context_root_, max_depth, page, context_root_ ? 200 : kCommentPageSize,
        guarded([this, generation, page](lemmy::Result<std::vector<lemmy::Comment>> result) {
            if (generation != generation_) return;
            loading_ = false;
            if (auto* error = std::get_if<lemmy::Error>(&result)) {
                message_ = "Couldn't load comments: " + error->message + ". Press g to retry.";
                has_more_pages_ = false;
                rebuild_rows(std::nullopt);
                return;
            }
            auto& comments = std::get<std::vector<lemmy::Comment>>(result);
            const size_t received = comments.size();
            const size_t before = tree_.size();
            tree_.add(std::move(comments));
            // A full page that added something new means there may be more.
            has_more_pages_ = !context_root_ && received >= static_cast<size_t>(kCommentPageSize) &&
                              tree_.size() > before;
            next_page_ = page + 1;
            message_ = tree_.empty() ? "No comments yet." : "";
            std::optional<int64_t> keep;
            const int selected = list_->selected();
            if (selected > 0 && selected - 1 < static_cast<int>(rows_.size())) {
                keep = rows_[static_cast<size_t>(selected - 1)].comment_id;
            }
            if (focus_pending_) {
                focus_pending_ = false;
                keep = focus_id_;
                if (focus_id_ && !tree_.find(*focus_id_)) host().toast("That comment was not found", ToastKind::Warning);
            }
            rebuild_rows(keep);
        }));
}

void PostScreen::load_replies(int64_t parent_id) {
    auto* client = host().client();
    if (!client) return;
    const auto generation = generation_;
    host().toast("Loading replies...", ToastKind::Info);
    client->list_comments(
        post_.id, sort_, parent_id, kMaxDepth, 1, kCommentPageSize,
        guarded([this, generation, parent_id](lemmy::Result<std::vector<lemmy::Comment>> result) {
            if (generation != generation_) return;
            if (auto* error = std::get_if<lemmy::Error>(&result)) {
                host().toast("Couldn't load replies: " + error->message, ToastKind::Error);
                return;
            }
            tree_.add(std::move(std::get<std::vector<lemmy::Comment>>(result)));
            rebuild_rows(parent_id);
            // Step onto the first newly shown reply.
            list_->move(1);
        }));
}

void PostScreen::add_message_row(const std::string& message) {
    auto& styles = view::Styles::get();
    auto* item = list_->add_item();
    add_label(item, message, styles.fonts().meta, styles.muted());
    rows_.push_back({Row::Kind::Message, 0});
}

void PostScreen::rebuild_rows(std::optional<int64_t> keep_selected) {
    const int previous_selection = list_->selected();
    list_->truncate(1);  // keep the post header
    rows_.clear();
    all_rows_ = tree_.rows();
    rendered_ = 0;
    if (context_root_) {
        auto& styles = view::Styles::get();
        auto* item = list_->add_item();
        add_label(item, "Single comment thread · Enter: show all comments", styles.fonts().meta_bold,
                  styles.accent());
        rows_.push_back({Row::Kind::AllComments, 0});
    }

    // Render enough to include the comment that should stay selected.
    size_t needed = kRenderBatch;
    if (previous_selection > 0) needed = std::max(needed, static_cast<size_t>(previous_selection) + kRenderAhead);
    if (keep_selected) {
        for (size_t i = 0; i < all_rows_.size(); ++i) {
            if (all_rows_[i].kind == lemmy::CommentRow::Kind::Comment &&
                all_rows_[i].comment->id == *keep_selected) {
                needed = std::max(needed, i + 1 + kRenderAhead);
                break;
            }
        }
    }
    render_more(needed);

    // Restore the selection on the same comment where possible.
    int target = previous_selection < 0 ? 0 : std::min(previous_selection, static_cast<int>(list_->count()) - 1);
    if (keep_selected) {
        for (size_t i = 0; i < rows_.size(); ++i) {
            if (rows_[i].kind == Row::Kind::Comment && rows_[i].comment_id == *keep_selected) {
                target = static_cast<int>(i) + 1;
                break;
            }
        }
    }
    list_->select(target);
}

void PostScreen::render_more(size_t count) {
    auto& styles = view::Styles::get();
    lv_obj_update_layout(list_->container());
    const int list_width = lv_obj_get_content_width(list_->container());

    const size_t end = std::min(all_rows_.size(), rendered_ + count);
    for (; rendered_ < end; ++rendered_) {
        const auto& row = all_rows_[rendered_];
        const auto& comment = *row.comment;
        auto* item = list_->add_item();
        const int indent = std::min(row.depth, kMaxIndentLevels) * kIndentPx;
        lv_obj_set_style_margin_left(item, indent, 0);
        lv_obj_set_width(item, list_width - indent);
        if (row.depth > 0) {
            const auto color = kDepthColors[(row.depth - 1) % std::size(kDepthColors)];
            lv_obj_set_style_border_color(item, lv_color_hex(color), LV_STATE_DEFAULT);
        }

        if (row.kind == lemmy::CommentRow::Kind::MoreReplies) {
            add_label(item,
                      "+ " + std::to_string(row.hidden_replies) +
                          (row.hidden_replies == 1 ? " more reply" : " more replies") +
                          " (Enter)",
                      styles.fonts().meta_bold, styles.accent());
            rows_.push_back({Row::Kind::MoreReplies, comment.id});
            continue;
        }

        auto* header = add_label(item, comment_header(comment, row, post_), styles.fonts().meta_bold,
                                 comment.creator.id == post_.creator.id ? styles.accent() : styles.muted(),
                                 false);
        lv_label_set_recolor(header, true);
        if (!row.collapsed) {
            add_label(item, comment_body(comment), styles.fonts().body,
                      comment.deleted || comment.removed ? styles.muted() : styles.text());
        }
        rows_.push_back({Row::Kind::Comment, comment.id, header});
    }

    if (rendered_ == all_rows_.size()) render_trailing_rows();
}

void PostScreen::render_trailing_rows() {
    auto& styles = view::Styles::get();
    if (!message_.empty()) add_message_row(message_);
    if (has_more_pages_ && !loading_) {
        auto* item = list_->add_item();
        add_label(item, "Load more comments", styles.fonts().meta_bold, styles.accent());
        rows_.push_back({Row::Kind::LoadMore, 0});
    }
}

void PostScreen::toggle_selected() {
    if (list_->selected() == 0) {
        open_image();
        return;
    }
    const int index = list_->selected() - 1;
    if (index < 0 || index >= static_cast<int>(rows_.size())) return;
    const auto& row = rows_[static_cast<size_t>(index)];
    if (row.kind != Row::Kind::Comment) return;
    tree_.toggle_collapsed(row.comment_id);
    rebuild_rows(row.comment_id);
}

void PostScreen::open_links() {
    if (const auto* comment = selected_comment()) {
        open_reader_for(host(), view_model(), assets(), picker_, post_links("", comment->content));
        return;
    }
    open_reader_for(host(), view_model(), assets(), picker_, post_links(post_.url, post_.body));
}

void PostScreen::activate_selected() {
    if (list_->selected() == 0) {
        // A link post without a picture opens its link instead.
        if (!image_box_ && !post_.url.empty()) {
            host().push(std::make_unique<ReaderScreen>(host(), view_model(), assets(), post_.url));
            return;
        }
        open_image();
        return;
    }
    const int index = list_->selected() - 1;
    if (index < 0 || index >= static_cast<int>(rows_.size())) return;
    const auto row = rows_[static_cast<size_t>(index)];
    switch (row.kind) {
        case Row::Kind::Comment:
            toggle_selected();
            break;
        case Row::Kind::MoreReplies:
            load_replies(row.comment_id);
            break;
        case Row::Kind::LoadMore:
            load_comment_page();
            break;
        case Row::Kind::AllComments:
            context_root_.reset();
            focus_pending_ = false;
            reload_comments();
            break;
        case Row::Kind::Message:
            break;
    }
}

void PostScreen::pick_sort() {
    std::vector<std::string> options;
    int current = 0;
    const auto& sorts = lemmy::comment_sorts();
    for (size_t i = 0; i < sorts.size(); ++i) {
        options.emplace_back(lemmy::label(sorts[i]));
        if (sorts[i] == sort_) current = static_cast<int>(i);
    }
    picker_.open("Sort comments", options, current, [this](int choice) {
        sort_ = lemmy::comment_sorts()[static_cast<size_t>(choice)];
        view_model().settings().comment_sort = sort_;
        host().save_settings();
        reload_comments();
    });
}

bool PostScreen::handle_key(uint32_t key) {
    if (picker_.is_open()) return picker_.handle_key(key);

    switch (key) {
        case 'j':
        case LV_KEY_DOWN:
            list_->move(1);
            return true;
        case 'k':
        case LV_KEY_UP:
            list_->move(-1);
            return true;
        case ' ':
        case LV_KEY_NEXT:
            list_->page(1);
            return true;
        case 'b':
        case LV_KEY_PREV:
            list_->page(-1);
            return true;
        case LV_KEY_ENTER:
        case LV_KEY_RIGHT:
            activate_selected();
            return true;
        case 'e':
            toggle_selected();
            return true;
        case 'u':
            vote_selected(1);
            return true;
        case 'd':
            vote_selected(-1);
            return true;
        case 's':
            save_selected();
            return true;
        case 'o':
            pick_sort();
            return true;
        case 'r':
            reply_to_selected();
            return true;
        case 'm':
            open_actions_menu();
            return true;
        case 'h':
            open_community_info();
            return true;
        case 'l':
            open_links();
            return true;
        case 'p':
            if (image_box_) {
                host().push(ImageScreen::for_post(host(), view_model(), assets(), post_));
            } else {
                host().toast("This post has no image", ToastKind::Info);
            }
            return true;
        case 'g':
            list_->select(0);
            reload_comments();
            return true;
        case LV_KEY_HOME:
            list_->select(0);
            return true;
        case LV_KEY_END:
            list_->select(static_cast<int>(list_->count()) - 1);
            return true;
        case 't':
            view_model().toggle_dark_mode();
            return true;
        default:
            return false;
    }
}

} // namespace screen
