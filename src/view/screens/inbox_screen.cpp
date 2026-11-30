/*
 * SPDX-License-Identifier: MIT
 */

#include "inbox_screen.h"

#include "conversation_screen.h"
#include "list_labels.h"
#include "post_actions.h"
#include "post_screen.h"
#include "profile_screen.h"
#include "styles.h"
#include "text.h"
#include "text_composer_screen.h"

#include <algorithm>

namespace screen {
namespace {

constexpr int kPageSize = 20;
constexpr size_t kBodyChars = 280;

size_t slot(lemmy::InboxKind kind) {
    return static_cast<size_t>(kind);
}

const char* verb(lemmy::InboxKind kind) {
    switch (kind) {
        case lemmy::InboxKind::Reply: return "replied";
        case lemmy::InboxKind::Mention: return "mentioned you";
        case lemmy::InboxKind::Message: return "sent a message";
    }
    return "";
}

std::string item_text(const lemmy::InboxItem& item) {
    if (item.kind == lemmy::InboxKind::Message) {
        return item.deleted ? "[deleted]" : lemmy::text::markdown_to_plain(item.content);
    }
    if (item.comment.removed) return "[removed by moderator]";
    if (item.comment.deleted) return "[deleted by author]";
    return lemmy::text::markdown_to_plain(item.comment.content);
}

} // namespace

InboxScreen::InboxScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(host, view_model, assets) {
    init();
}

std::string InboxScreen::title() const {
    std::string title = "Inbox";
    switch (filter_) {
        case Filter::All: break;
        case Filter::Replies: title += " · Replies"; break;
        case Filter::Mentions: title += " · Mentions"; break;
        case Filter::Messages: title += " · Messages"; break;
    }
    if (unread_only_) title += " · Unread";
    return title;
}

std::vector<view::widgets::HelpRow> InboxScreen::help_rows() const {
    return {
        {"f x  Space b", "Move, page down / up"},
        {"Enter / c", "Open the thread or conversation"},
        {"r", "Reply"},
        {"u  d", "Upvote / downvote a comment"},
        {"m  a", "Mark read / unread, mark all read"},
        {"v  o", "Filter by kind / unread only"},
        {"p", "Sender's profile"},
        {"g  t", "Refresh / light-dark"},
        {"Esc / z", "Back"},
    };
}

void InboxScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectableList>(content);
    list_->set_on_selection_changed([this](int index) {
        if (load_more_row_ && index == static_cast<int>(rows_.size())) load_more();
    });
    set_footer("f/x move  c open  r reply  m read  v filter  ? keys");
    reload();
}

bool InboxScreen::wants(lemmy::InboxKind kind) const {
    switch (filter_) {
        case Filter::All: return true;
        case Filter::Replies: return kind == lemmy::InboxKind::Reply;
        case Filter::Mentions: return kind == lemmy::InboxKind::Mention;
        case Filter::Messages: return kind == lemmy::InboxKind::Message;
    }
    return true;
}

void InboxScreen::reload() {
    ++generation_;
    items_.clear();
    rows_.clear();
    list_->clear();
    load_more_row_ = false;
    pending_ = 0;
    refresh_title();
    set_status("Loading...");
    for (auto kind : {lemmy::InboxKind::Reply, lemmy::InboxKind::Mention, lemmy::InboxKind::Message}) {
        next_page_[slot(kind)] = 1;
        has_more_[slot(kind)] = false;
        if (wants(kind)) fetch(kind, 1);
    }
    host().refresh_unread();
}

void InboxScreen::load_more() {
    if (pending_ > 0) return;
    for (auto kind : {lemmy::InboxKind::Reply, lemmy::InboxKind::Mention, lemmy::InboxKind::Message}) {
        if (wants(kind) && has_more_[slot(kind)]) fetch(kind, next_page_[slot(kind)]);
    }
    if (pending_ > 0) host().toast("Loading more...", ToastKind::Info);
}

void InboxScreen::fetch(lemmy::InboxKind kind, int page) {
    auto* client = host().client();
    if (!client) return;
    ++pending_;
    const auto generation = generation_;
    auto done = guarded([this, kind, page, generation](lemmy::Result<std::vector<lemmy::InboxItem>> result) {
        if (generation != generation_) return;
        --pending_;
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            host().toast("Couldn't load the inbox: " + error->message, ToastKind::Error);
            has_more_[slot(kind)] = false;
        } else {
            auto& batch = std::get<std::vector<lemmy::InboxItem>>(result);
            has_more_[slot(kind)] = batch.size() >= static_cast<size_t>(kPageSize);
            next_page_[slot(kind)] = page + 1;
            const auto me = host().site().me.id;
            for (auto& item : batch) {
                // The message list includes ones the user sent; the inbox
                // shows only what they received.
                if (item.kind == lemmy::InboxKind::Message && item.creator.id == me) continue;
                const bool seen = std::any_of(items_.begin(), items_.end(), [&item](const lemmy::InboxItem& other) {
                    return other.kind == item.kind && other.id == item.id;
                });
                if (!seen) items_.push_back(std::move(item));
            }
        }
        if (pending_ == 0) loaded();
    });
    switch (kind) {
        case lemmy::InboxKind::Reply:
            client->list_replies(page, kPageSize, unread_only_, std::move(done));
            break;
        case lemmy::InboxKind::Mention:
            client->list_mentions(page, kPageSize, unread_only_, std::move(done));
            break;
        case lemmy::InboxKind::Message:
            client->list_private_messages(page, kPageSize, unread_only_, std::move(done));
            break;
    }
}

void InboxScreen::loaded() {
    // Keep the selected item selected across a load-more.
    const int previous = selected_index();
    const auto keep = previous >= 0 ? std::optional<std::pair<lemmy::InboxKind, int64_t>>(
                                          {items_[static_cast<size_t>(previous)].kind,
                                           items_[static_cast<size_t>(previous)].id})
                                    : std::nullopt;
    std::stable_sort(items_.begin(), items_.end(), [](const lemmy::InboxItem& a, const lemmy::InboxItem& b) {
        return a.published > b.published;  // ISO-8601 sorts as text
    });
    show();
    if (keep) {
        for (size_t i = 0; i < rows_.size(); ++i) {
            const auto& item = items_[rows_[i].item];
            if (item.kind == keep->first && item.id == keep->second) {
                list_->select(static_cast<int>(i));
                break;
            }
        }
    }
}

void InboxScreen::show() {
    auto& styles = view::Styles::get();
    const int selected = list_->selected();
    list_->clear();
    rows_.clear();
    load_more_row_ = false;
    for (size_t i = 0; i < items_.size(); ++i) {
        const auto& entry = items_[i];
        auto* item = list_->add_item();
        lv_obj_set_style_pad_row(item, 1, 0);
        auto* header = labels::add(item, "", styles.fonts().meta_bold, styles.muted(), false);
        lv_label_set_recolor(header, true);
        if (entry.kind != lemmy::InboxKind::Message) {
            std::string where = "on " + lemmy::text::single_line(entry.comment.post_name);
            if (!entry.comment.community.name.empty()) where += " · " + entry.comment.community.handle();
            labels::add(item, where, styles.fonts().meta, styles.muted(), false);
        }
        labels::add(item, labels::clip(item_text(entry), kBodyChars), styles.fonts().body, styles.text());
        rows_.push_back({i, header});
        update_header(rows_.size() - 1);
    }
    const bool more = std::any_of(has_more_.begin(), has_more_.end(), [](bool b) { return b; });
    if (more) {
        auto* item = list_->add_item();
        labels::add(item, "Load more", styles.fonts().meta_bold, styles.accent());
        load_more_row_ = true;
    }
    if (items_.empty()) {
        set_status(unread_only_ ? "No unread messages.\nPress o to show everything." : "Your inbox is empty.");
        return;
    }
    set_status("");
    list_->select(std::clamp(selected, 0, static_cast<int>(list_->count()) - 1));
}

void InboxScreen::update_header(size_t row) {
    if (row >= rows_.size()) return;
    auto& styles = view::Styles::get();
    const auto& entry = items_[rows_[row].item];
    std::string text = entry.read ? "" : "● ";
    text += actions::escape_recolor(entry.creator.handle()) + " " + verb(entry.kind);
    if (entry.kind != lemmy::InboxKind::Message) {
        text += " · " + actions::score_text(entry.comment.score, entry.comment.my_vote, true);
    }
    text += " · " + lemmy::text::format_age(entry.published);
    lv_label_set_text(rows_[row].header, text.c_str());
    labels::restyle(rows_[row].header, entry.read ? styles.accent() : styles.muted(),
                    entry.read ? styles.muted() : styles.accent());
}

int InboxScreen::selected_index() const {
    const int index = list_->selected();
    if (index < 0 || index >= static_cast<int>(rows_.size())) return -1;
    return static_cast<int>(rows_[static_cast<size_t>(index)].item);
}

const lemmy::InboxItem* InboxScreen::selected_item() const {
    const int index = selected_index();
    return index < 0 ? nullptr : &items_[static_cast<size_t>(index)];
}

void InboxScreen::set_read(size_t index, bool read) {
    auto* client = host().client();
    if (!client || index >= items_.size() || items_[index].read == read) return;
    items_[index].read = read;
    host().adjust_unread(read ? -1 : 1);
    for (size_t row = 0; row < rows_.size(); ++row) {
        if (rows_[row].item == index) update_header(row);
    }
    const auto snapshot = items_[index];
    client->mark_inbox_read(snapshot, read, guarded([this, snapshot, read](lemmy::Result<bool> result) {
        auto* error = std::get_if<lemmy::Error>(&result);
        if (!error) return;
        host().toast("Couldn't mark it " + std::string(read ? "read: " : "unread: ") + error->message,
                     ToastKind::Error);
        host().refresh_unread();
        for (size_t i = 0; i < items_.size(); ++i) {
            if (items_[i].kind != snapshot.kind || items_[i].id != snapshot.id) continue;
            items_[i].read = !read;
            for (size_t row = 0; row < rows_.size(); ++row) {
                if (rows_[row].item == i) update_header(row);
            }
        }
    }));
}

void InboxScreen::open_selected() {
    if (load_more_row_ && list_->selected() == static_cast<int>(rows_.size())) {
        load_more();
        return;
    }
    const int index = selected_index();
    if (index < 0) return;
    const auto item = items_[static_cast<size_t>(index)];
    set_read(static_cast<size_t>(index), true);
    if (item.kind == lemmy::InboxKind::Message) {
        host().push(std::make_unique<ConversationScreen>(host(), view_model(), assets(), item.creator));
        return;
    }
    auto* client = host().client();
    if (!client) return;
    host().toast("Opening thread...", ToastKind::Info);
    client->get_post(item.comment.post_id, guarded([this, comment = item.comment](lemmy::Result<lemmy::PostDetail> result) {
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            host().toast("Couldn't open the post: " + error->message, ToastKind::Error);
            return;
        }
        host().push(PostScreen::for_comment(host(), view_model(), assets(),
                                            std::get<lemmy::PostDetail>(result).post, comment));
    }));
}

void InboxScreen::reply_to_selected() {
    const int index = selected_index();
    if (index < 0) return;
    const auto item = items_[static_cast<size_t>(index)];
    TextComposerScreen::Options options;
    options.title = "Reply to " + item.creator.handle();
    options.context = lemmy::text::single_line(item_text(item));
    options.placeholder = item.kind == lemmy::InboxKind::Message ? "Write your message" : "Write your reply (Markdown)";
    // The composer sits on top of this screen, so `this` outlives it.
    options.submit = [this, item](const std::string& text, TextComposerScreen::Done done) {
        auto* client = host().client();
        if (!client) return;
        auto finished = [this, done, kind = item.kind, id = item.id](const lemmy::Error* error, const char* message) {
            if (error) {
                done(error);
                return;
            }
            // Look the item up again: the list may have reloaded meanwhile.
            for (size_t i = 0; i < items_.size(); ++i) {
                if (items_[i].kind == kind && items_[i].id == id) set_read(i, true);
            }
            host().toast(message, ToastKind::Success);
            done(nullptr);
        };
        if (item.kind == lemmy::InboxKind::Message) {
            client->send_private_message(item.creator.id, text,
                                         guarded([finished](lemmy::Result<lemmy::InboxItem> result) {
                finished(std::get_if<lemmy::Error>(&result), "Message sent");
            }));
        } else {
            client->create_comment(item.comment.post_id, item.comment.id, text,
                                   guarded([finished](lemmy::Result<lemmy::Comment> result) {
                finished(std::get_if<lemmy::Error>(&result), "Reply posted");
            }));
        }
    };
    host().push(std::make_unique<TextComposerScreen>(host(), view_model(), assets(), std::move(options)));
}

void InboxScreen::vote_selected(int direction) {
    const int index = selected_index();
    if (index < 0) return;
    const auto& item = items_[static_cast<size_t>(index)];
    if (item.kind == lemmy::InboxKind::Message) return;
    actions::vote_comment(host(), item.comment, direction, guarded([this](const lemmy::Comment& comment) {
        for (size_t i = 0; i < items_.size(); ++i) {
            if (items_[i].kind == lemmy::InboxKind::Message || items_[i].comment.id != comment.id) continue;
            // Keep the post and community the vote response may lack.
            items_[i].comment.score = comment.score;
            items_[i].comment.my_vote = comment.my_vote;
            for (size_t row = 0; row < rows_.size(); ++row) {
                if (rows_[row].item == i) update_header(row);
            }
        }
    }));
}

void InboxScreen::mark_all_read() {
    picker_.open("Mark everything read?", {"Cancel", "Mark all read"}, 1, [this](int choice) {
        if (choice != 1 || !host().client()) return;
        host().client()->mark_all_read(guarded([this](lemmy::Result<bool> result) {
            if (auto* error = std::get_if<lemmy::Error>(&result)) {
                host().toast("Couldn't mark all read: " + error->message, ToastKind::Error);
                return;
            }
            for (auto& item : items_) item.read = true;
            for (size_t row = 0; row < rows_.size(); ++row) update_header(row);
            host().refresh_unread();
            host().toast("All marked read", ToastKind::Success);
        }));
    });
}

void InboxScreen::pick_filter() {
    picker_.open("Show", {"Everything", "Replies", "Mentions", "Messages"}, static_cast<int>(filter_),
                 [this](int choice) {
        filter_ = static_cast<Filter>(choice);
        reload();
    });
}

bool InboxScreen::handle_key(uint32_t key) {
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
            open_selected();
            return true;
        case 'r':
            reply_to_selected();
            return true;
        case 'u':
            vote_selected(1);
            return true;
        case 'd':
            vote_selected(-1);
            return true;
        case 'm':
            if (const int index = selected_index(); index >= 0) {
                set_read(static_cast<size_t>(index), !items_[static_cast<size_t>(index)].read);
            }
            return true;
        case 'a':
            mark_all_read();
            return true;
        case 'v':
            pick_filter();
            return true;
        case 'o':
            unread_only_ = !unread_only_;
            reload();
            return true;
        case 'p':
            if (const auto* item = selected_item()) {
                host().push(std::make_unique<ProfileScreen>(host(), view_model(), assets(), item->creator));
            }
            return true;
        case 'g':
            reload();
            return true;
        case LV_KEY_HOME:
            list_->select(0);
            return true;
        case LV_KEY_END:
            if (list_->count() > 0) list_->select(static_cast<int>(list_->count()) - 1);
            return true;
        case 't':
            view_model().toggle_dark_mode();
            return true;
        default:
            return false;
    }
}

} // namespace screen
