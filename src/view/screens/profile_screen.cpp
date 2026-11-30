/*
 * SPDX-License-Identifier: MIT
 */

#include "profile_screen.h"

#include "conversation_screen.h"
#include "list_labels.h"
#include "post_actions.h"
#include "post_screen.h"
#include "styles.h"
#include "text.h"

#include <algorithm>

namespace screen {
namespace {

constexpr int kPageSize = 20;
constexpr size_t kBodyChars = 240;

std::string comment_text(const lemmy::Comment& comment) {
    if (comment.removed) return "[removed by moderator]";
    if (comment.deleted) return "[deleted by author]";
    return lemmy::text::markdown_to_plain(comment.content);
}

} // namespace

ProfileScreen::ProfileScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets,
                             lemmy::Person person)
    : BaseScreen(host, view_model, assets), person_(std::move(person)) {
    init();
}

std::string ProfileScreen::title() const {
    std::string title = person_.handle();
    if (filter_ == Filter::Posts) title += " · Posts";
    if (filter_ == Filter::Comments) title += " · Comments";
    return title;
}

std::vector<view::widgets::HelpRow> ProfileScreen::help_rows() const {
    return {
        {"f x  Space b", "Move, page down / up"},
        {"Enter / c", "Open post or comment"},
        {"w", "Send a message"},
        {"v", "Overview / posts / comments"},
        {"g  t", "Refresh / light-dark"},
        {"Esc / z", "Back"},
    };
}

bool ProfileScreen::is_me() {
    return host().logged_in() && host().site().me.id == person_.id;
}

void ProfileScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectableList>(content);
    list_->set_on_selection_changed([this](int index) {
        if (index >= 1 && index - 1 < static_cast<int>(rows_.size()) &&
            rows_[static_cast<size_t>(index - 1)].kind == Row::Kind::LoadMore) {
            load_page(next_page_);
        }
    });
    set_footer(is_me() ? "f/x move  c open  v filter  z back  ? keys"
                       : "f/x move  c open  w message  v filter  z back  ? keys");
    reload();
}

void ProfileScreen::reload() {
    ++generation_;
    posts_.clear();
    comments_.clear();
    rows_.clear();
    list_->clear();
    loaded_ = false;
    next_page_ = 1;
    has_more_ = false;
    loading_ = false;
    set_status("Loading...");
    load_page(1);
}

void ProfileScreen::load_page(int page) {
    auto* client = host().client();
    if (!client || loading_) return;
    loading_ = true;
    const auto generation = generation_;
    client->get_person(person_.id, page, kPageSize,
                       guarded([this, page, generation](lemmy::Result<lemmy::PersonDetails> result) {
        if (generation != generation_) return;
        loading_ = false;
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            if (!loaded_) {
                set_status("Couldn't load the profile.\n" + error->message + "\nPress g to retry.", true);
            } else {
                host().toast("Couldn't load more: " + error->message, ToastKind::Error);
            }
            return;
        }
        auto details = std::move(std::get<lemmy::PersonDetails>(result));
        has_more_ = details.posts.size() >= static_cast<size_t>(kPageSize) ||
                    details.comments.size() >= static_cast<size_t>(kPageSize);
        next_page_ = page + 1;
        for (auto& post : details.posts) {
            if (std::none_of(posts_.begin(), posts_.end(), [&post](const lemmy::Post& p) { return p.id == post.id; })) {
                posts_.push_back(std::move(post));
            }
        }
        for (auto& comment : details.comments) {
            if (std::none_of(comments_.begin(), comments_.end(),
                             [&comment](const lemmy::Comment& c) { return c.id == comment.id; })) {
                comments_.push_back(std::move(comment));
            }
        }
        details.posts.clear();
        details.comments.clear();
        if (!loaded_) {
            details_ = std::move(details);
            if (!details_.person.name.empty()) person_ = details_.person;
            loaded_ = true;
            refresh_title();
        }
        show();
    }));
}

void ProfileScreen::build_header() {
    auto& styles = view::Styles::get();
    auto* item = list_->add_item();
    lv_obj_set_style_pad_row(item, 2, 0);
    const auto& person = details_.person;
    const std::string name = person.display_name.empty() ? person.name : person.display_name;
    labels::add(item, name, styles.fonts().title, styles.text());
    std::string handle = person.handle();
    if (person.bot) handle += " · bot";
    if (is_me()) handle += " · you";
    labels::add(item, handle, styles.fonts().meta, styles.accent(), false);
    std::string counts = lemmy::text::compact_number(details_.post_count) + " posts · " +
                         lemmy::text::compact_number(details_.comment_count) + " comments";
    if (!details_.published.empty()) counts += " · joined " + lemmy::text::format_age(details_.published) + " ago";
    labels::add(item, counts, styles.fonts().meta, styles.muted());
    if (!details_.moderates.empty()) {
        std::string mods = "Moderates ";
        for (size_t i = 0; i < details_.moderates.size(); ++i) {
            if (i > 0) mods += ", ";
            mods += details_.moderates[i].handle();
        }
        labels::add(item, mods, styles.fonts().meta, styles.muted());
    }
    if (!details_.bio.empty()) {
        auto* bio = labels::add(item, lemmy::text::markdown_to_plain(details_.bio), styles.fonts().body, styles.text());
        lv_obj_set_style_pad_top(bio, 3, 0);
    }
}

void ProfileScreen::show() {
    auto& styles = view::Styles::get();
    const int selected = list_->selected();
    list_->clear();
    rows_.clear();
    set_status("");
    build_header();

    // Posts and comments interleaved by date.
    struct Entry {
        Row::Kind kind;
        size_t index;
        const std::string* published;
    };
    std::vector<Entry> entries;
    if (filter_ != Filter::Comments) {
        for (size_t i = 0; i < posts_.size(); ++i) entries.push_back({Row::Kind::Post, i, &posts_[i].published});
    }
    if (filter_ != Filter::Posts) {
        for (size_t i = 0; i < comments_.size(); ++i) {
            entries.push_back({Row::Kind::Comment, i, &comments_[i].published});
        }
    }
    std::stable_sort(entries.begin(), entries.end(),
                     [](const Entry& a, const Entry& b) { return *a.published > *b.published; });

    for (const auto& entry : entries) {
        auto* item = list_->add_item();
        lv_obj_set_style_pad_row(item, 1, 0);
        if (entry.kind == Row::Kind::Post) {
            const auto& post = posts_[entry.index];
            labels::add(item, lemmy::text::single_line(lemmy::text::markdown_to_plain(post.name)),
                        styles.fonts().item, styles.text());
            auto* meta = labels::add(item,
                                     "Post in " + actions::escape_recolor(post.community.handle()) + " · " +
                                         actions::score_text(post.score, post.my_vote, true) + " · " +
                                         lemmy::text::compact_number(post.comments) + " comments · " +
                                         lemmy::text::format_age(post.published),
                                     styles.fonts().meta, styles.muted(), false);
            lv_label_set_recolor(meta, true);
        } else {
            const auto& comment = comments_[entry.index];
            auto* meta = labels::add(item,
                                     "Comment on " + actions::escape_recolor(lemmy::text::single_line(comment.post_name)) +
                                         " · " + actions::score_text(comment.score, comment.my_vote, true) + " · " +
                                         lemmy::text::format_age(comment.published),
                                     styles.fonts().meta_bold, styles.muted(), false);
            lv_label_set_recolor(meta, true);
            labels::add(item, labels::clip(comment_text(comment), kBodyChars), styles.fonts().body,
                        comment.deleted || comment.removed ? styles.muted() : styles.text());
        }
        rows_.push_back({entry.kind, entry.index});
    }

    if (has_more_) {
        auto* item = list_->add_item();
        labels::add(item, "Load more", styles.fonts().meta_bold, styles.accent());
        rows_.push_back({Row::Kind::LoadMore, 0});
    } else if (entries.empty()) {
        auto* item = list_->add_item();
        labels::add(item, filter_ == Filter::Comments ? "No comments yet."
                          : filter_ == Filter::Posts  ? "No posts yet."
                                                      : "No posts or comments yet.",
                    styles.fonts().meta, styles.muted());
    }
    list_->select(std::clamp(selected, 0, static_cast<int>(list_->count()) - 1));
}

void ProfileScreen::open_selected() {
    const int index = list_->selected() - 1;
    if (index < 0 || index >= static_cast<int>(rows_.size())) return;
    const auto row = rows_[static_cast<size_t>(index)];
    switch (row.kind) {
        case Row::Kind::Post:
            host().push(std::make_unique<PostScreen>(host(), view_model(), assets(), posts_[row.index]));
            break;
        case Row::Kind::Comment: {
            auto* client = host().client();
            if (!client) return;
            const auto comment = comments_[row.index];
            host().toast("Opening thread...", ToastKind::Info);
            client->get_post(comment.post_id, guarded([this, comment](lemmy::Result<lemmy::PostDetail> result) {
                if (auto* error = std::get_if<lemmy::Error>(&result)) {
                    host().toast("Couldn't open the post: " + error->message, ToastKind::Error);
                    return;
                }
                host().push(PostScreen::for_comment(host(), view_model(), assets(),
                                                    std::get<lemmy::PostDetail>(result).post, comment));
            }));
            break;
        }
        case Row::Kind::LoadMore:
            load_page(next_page_);
            break;
    }
}

void ProfileScreen::pick_filter() {
    picker_.open("Show", {"Overview", "Posts", "Comments"}, static_cast<int>(filter_), [this](int choice) {
        filter_ = static_cast<Filter>(choice);
        refresh_title();
        if (loaded_) show();
    });
}

bool ProfileScreen::handle_key(uint32_t key) {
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
        case 'w':
            if (is_me()) return true;
            if (!actions::require_login(host(), "send messages")) return true;
            host().push(std::make_unique<ConversationScreen>(host(), view_model(), assets(), person_));
            return true;
        case 'v':
            pick_filter();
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
