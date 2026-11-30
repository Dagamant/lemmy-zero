/*
 * SPDX-License-Identifier: MIT
 */

#include "search_screen.h"

#include "feed_screen.h"
#include "list_labels.h"
#include "post_actions.h"
#include "post_screen.h"
#include "profile_screen.h"
#include "styles.h"
#include "text.h"

#include <algorithm>
#include <cctype>

namespace screen {
namespace {

constexpr int kPageSize = 20;
constexpr size_t kBodyChars = 200;

std::string lower(std::string value) {
    for (auto& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

} // namespace

SearchScreen::SearchScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets,
                           std::optional<lemmy::Community> scope)
    : BaseScreen(host, view_model, assets), scope_(std::move(scope)) {
    init();
}

std::string SearchScreen::title() const {
    std::string title = scope_ ? "Search " + scope_->handle() : std::string("Search");
    return title + " · " + lemmy::label(type_);
}

std::vector<view::widgets::HelpRow> SearchScreen::help_rows() const {
    return {
        {"Enter", "Search, or open a result"},
        {"Tab", "Posts / comments / communities / users"},
        {"Down / Up", "Into the results / back to the box"},
        {"f x  Space b", "Move in the results"},
        {"/", "Back to the search box"},
        {"Esc", "Back"},
    };
}

void SearchScreen::build_content(lv_obj_t* content) {
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(content, 3, 0);
    lv_obj_set_style_pad_row(content, 3, 0);
    field_ = std::make_unique<view::widgets::TextField>(content, scope_ ? "Search this community" : "Search", 0, 200);

    auto* holder = lv_obj_create(content);
    lv_obj_remove_style_all(holder);
    lv_obj_set_width(holder, LV_PCT(100));
    lv_obj_set_flex_grow(holder, 1);
    lv_obj_clear_flag(holder, LV_OBJ_FLAG_SCROLLABLE);
    list_ = std::make_unique<view::widgets::SelectableList>(holder);
    list_->set_on_selection_changed([this](int index) {
        if (has_more_ && !loading_ && index == static_cast<int>(result_count())) run(next_page_);
    });

    status_label_ = labels::add(holder, "Type and press Enter. Tab changes what to search for.",
                                view::Styles::get().fonts().meta, view::Styles::get().muted());
    lv_obj_add_flag(status_label_, LV_OBJ_FLAG_FLOATING);
    lv_obj_align(status_label_, LV_ALIGN_TOP_LEFT, 2, 2);
    focus_field(true);
}

void SearchScreen::update_footer() {
    set_footer(in_field_ ? std::string("Enter search  Tab ") + lemmy::label(type_) + "  Down results  Esc back"
                         : "f/x move  c open  / search box  Tab type  ? keys");
}

void SearchScreen::focus_field(bool in_field) {
    in_field_ = in_field;
    field_->set_focused(in_field);
    update_footer();
}

size_t SearchScreen::result_count() const {
    switch (type_) {
        case lemmy::SearchType::Posts: return results_.posts.size();
        case lemmy::SearchType::Comments: return results_.comments.size();
        case lemmy::SearchType::Communities: return results_.communities.size();
        case lemmy::SearchType::Users: return results_.users.size();
    }
    return 0;
}

void SearchScreen::next_type() {
    if (scope_) {
        type_ = type_ == lemmy::SearchType::Posts ? lemmy::SearchType::Comments : lemmy::SearchType::Posts;
    } else {
        type_ = static_cast<lemmy::SearchType>((static_cast<int>(type_) + 1) % 4);
    }
    refresh_title();
    update_footer();
    if (!query_.empty()) {
        run(1);
    } else {
        results_ = {};
        show(false);
    }
}

void SearchScreen::run(int page) {
    auto* client = host().client();
    if (!client) return;
    if (page == 1) {
        query_ = field_->text();
        const auto first = query_.find_first_not_of(" \t\n");
        if (first == std::string::npos) {
            query_.clear();
            return;
        }
        query_ = query_.substr(first, query_.find_last_not_of(" \t\n") - first + 1);
        results_ = {};
        list_->clear();
        lv_label_set_text(status_label_, "Searching...");
        lv_obj_remove_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
    }
    loading_ = true;
    const auto generation = ++generation_;
    const std::optional<int64_t> community_id = scope_ ? std::optional<int64_t>(scope_->id) : std::nullopt;
    client->search(query_, type_, community_id, page, kPageSize,
                   guarded([this, page, generation](lemmy::Result<lemmy::SearchResults> result) {
        if (generation != generation_) return;
        loading_ = false;
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            if (page == 1) {
                lv_label_set_text(status_label_, ("Search failed: " + error->message).c_str());
                lv_obj_remove_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
            } else {
                host().toast("Couldn't load more: " + error->message, ToastKind::Error);
            }
            return;
        }
        auto& batch = std::get<lemmy::SearchResults>(result);
        has_more_ = batch.size() >= static_cast<size_t>(kPageSize);
        next_page_ = page + 1;
        auto append = [](auto& into, auto& from) {
            for (auto& entry : from) {
                const bool seen = std::any_of(into.begin(), into.end(), [&entry](const auto& e) { return e.id == entry.id; });
                if (!seen) into.push_back(std::move(entry));
            }
        };
        append(results_.posts, batch.posts);
        append(results_.comments, batch.comments);
        append(results_.communities, batch.communities);
        append(results_.users, batch.users);
        show(page > 1);
        if (page == 1) focus_field(result_count() == 0);
    }));
}

void SearchScreen::show(bool keep_selection) {
    auto& styles = view::Styles::get();
    const int selected = list_->selected();
    list_->clear();
    for (const auto& post : type_ == lemmy::SearchType::Posts ? results_.posts : std::vector<lemmy::Post>{}) {
        auto* item = list_->add_item();
        lv_obj_set_style_pad_row(item, 1, 0);
        labels::add(item, lemmy::text::single_line(lemmy::text::markdown_to_plain(post.name)), styles.fonts().item,
                    styles.text());
        auto* meta = labels::add(item,
                                 actions::escape_recolor(post.community.handle()) + " · " +
                                     actions::score_text(post.score, post.my_vote, true) + " · " +
                                     lemmy::text::compact_number(post.comments) + " comments · " +
                                     lemmy::text::format_age(post.published),
                                 styles.fonts().meta, styles.muted(), false);
        lv_label_set_recolor(meta, true);
    }
    if (type_ == lemmy::SearchType::Comments) {
        for (const auto& comment : results_.comments) {
            auto* item = list_->add_item();
            lv_obj_set_style_pad_row(item, 1, 0);
            labels::add(item,
                        comment.creator.handle() + " on " + lemmy::text::single_line(comment.post_name) + " · " +
                            lemmy::text::format_age(comment.published),
                        styles.fonts().meta_bold, styles.muted(), false);
            labels::add(item, labels::clip(lemmy::text::markdown_to_plain(comment.content), kBodyChars),
                        styles.fonts().body, styles.text());
        }
    }
    if (type_ == lemmy::SearchType::Communities) {
        for (const auto& community : results_.communities) {
            auto* item = list_->add_item();
            lv_obj_set_style_pad_row(item, 0, 0);
            labels::add(item, community.handle(), styles.fonts().item, styles.text(), false);
            std::string meta = lemmy::text::single_line(community.title);
            if (community.subscribers > 0) meta += " · " + lemmy::text::compact_number(community.subscribers) + " members";
            if (community.subscribed == lemmy::SubscribedState::Subscribed) meta += " · Joined";
            labels::add(item, meta, styles.fonts().meta, styles.muted(), false);
        }
    }
    if (type_ == lemmy::SearchType::Users) {
        for (const auto& user : results_.users) {
            auto* item = list_->add_item();
            labels::add(item, user.handle() + (user.bot ? " · bot" : ""), styles.fonts().item, styles.text(), false);
        }
    }
    if (has_more_) {
        auto* item = list_->add_item();
        labels::add(item, "Load more", styles.fonts().meta_bold, styles.accent(), false);
    }
    if (list_->count() == 0) {
        lv_label_set_text(status_label_, query_.empty() ? "Type and press Enter. Tab changes what to search for."
                                                        : ("No " + lower(lemmy::label(type_)) + " found for \"" +
                                                           query_ + "\".").c_str());
        lv_obj_remove_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_add_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
    list_->select(keep_selection ? std::clamp(selected, 0, static_cast<int>(list_->count()) - 1) : 0);
}

void SearchScreen::open_selected() {
    const int index = list_->selected();
    if (index < 0) return;
    if (index == static_cast<int>(result_count())) {
        if (has_more_ && !loading_) run(next_page_);
        return;
    }
    const auto i = static_cast<size_t>(index);
    switch (type_) {
        case lemmy::SearchType::Posts:
            if (i < results_.posts.size()) {
                host().push(std::make_unique<PostScreen>(host(), view_model(), assets(), results_.posts[i]));
            }
            break;
        case lemmy::SearchType::Comments: {
            if (i >= results_.comments.size() || !host().client()) return;
            const auto comment = results_.comments[i];
            host().toast("Opening thread...", ToastKind::Info);
            host().client()->get_post(comment.post_id, guarded([this, comment](lemmy::Result<lemmy::PostDetail> result) {
                if (auto* error = std::get_if<lemmy::Error>(&result)) {
                    host().toast("Couldn't open the post: " + error->message, ToastKind::Error);
                    return;
                }
                host().push(PostScreen::for_comment(host(), view_model(), assets(),
                                                    std::get<lemmy::PostDetail>(result).post, comment));
            }));
            break;
        }
        case lemmy::SearchType::Communities:
            if (i < results_.communities.size()) {
                host().push(std::make_unique<FeedScreen>(host(), view_model(), assets(), results_.communities[i]));
            }
            break;
        case lemmy::SearchType::Users:
            if (i < results_.users.size()) {
                host().push(std::make_unique<ProfileScreen>(host(), view_model(), assets(), results_.users[i]));
            }
            break;
    }
}

bool SearchScreen::handle_key(uint32_t key) {
    if (key == LV_KEY_NEXT) {  // Tab
        next_type();
        return true;
    }
    if (in_field_) {
        switch (key) {
            case LV_KEY_ENTER:
                run(1);
                return true;
            case LV_KEY_DOWN:
                if (list_->count() > 0) focus_field(false);
                return true;
            case LV_KEY_ESC:
                return false;
            default:
                field_->handle_key(key);
                return true;
        }
    }
    switch (key) {
        case 'j':
        case LV_KEY_DOWN:
            list_->move(1);
            return true;
        case 'k':
        case LV_KEY_UP:
            if (list_->selected() <= 0) focus_field(true);
            else list_->move(-1);
            return true;
        case ' ':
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
        case '/':
            focus_field(true);
            return true;
        default:
            return false;
    }
}

} // namespace screen
