/*
 * SPDX-License-Identifier: MIT
 */

#include "subscriptions_screen.h"

#include "feed_screen.h"
#include "styles.h"
#include "text.h"

#include <algorithm>
#include <cctype>

namespace screen {
namespace {

constexpr int kPageSize = 50;
constexpr int kMaxPages = 40;  // 2000 communities

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

} // namespace

SubscriptionsScreen::SubscriptionsScreen(Host& host,
                                         viewmodel::BaseViewModel& view_model,
                                         app::AssetManager& assets)
    : BaseScreen(host, view_model, assets) {
    init();
}

std::string SubscriptionsScreen::title() const {
    return loading_ || communities_.empty() ? "Subscriptions"
                                            : "Subscriptions · " + std::to_string(communities_.size());
}

std::vector<view::widgets::HelpRow> SubscriptionsScreen::help_rows() const {
    return {
        {"f x  Space b", "Move, page down / up"},
        {"Enter / c", "Open community"},
        {"m", "Leave / rejoin community"},
        {"s", "Favourite (listed first)"},
        {"g", "Refresh"},
        {"Esc / z", "Back"},
    };
}

void SubscriptionsScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectableList>(content);
    set_footer("f/x move  c open  s favourite  m leave  z back  ? keys");
    set_status("Loading...");
    loading_ = true;
    load_page(1);
}

void SubscriptionsScreen::load_page(int page) {
    auto* client = host().client();
    if (!client) return;
    client->list_subscriptions(page, kPageSize,
                               guarded([this, page](lemmy::Result<std::vector<lemmy::Community>> result) {
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            loading_ = false;
            if (communities_.empty()) {
                set_status("Couldn't load subscriptions.\n" + error->message + "\nPress g to retry.", true);
            } else {
                host().toast("Couldn't load all subscriptions: " + error->message, ToastKind::Error);
                show_all();
            }
            return;
        }
        auto& batch = std::get<std::vector<lemmy::Community>>(result);
        const size_t received = batch.size();
        for (auto& community : batch) {
            const bool seen = std::any_of(communities_.begin(), communities_.end(),
                                          [&community](const lemmy::Community& c) { return c.id == community.id; });
            if (!seen) communities_.push_back(std::move(community));
        }
        if (received >= static_cast<size_t>(kPageSize) && page < kMaxPages) {
            set_status("Loading... " + std::to_string(communities_.size()));
            load_page(page + 1);
            return;
        }
        loading_ = false;
        show_all();
    }));
}

void SubscriptionsScreen::show_all() {
    const auto& settings = view_model().settings();
    // Favourites first, then alphabetical.
    std::sort(communities_.begin(), communities_.end(),
              [&settings](const lemmy::Community& a, const lemmy::Community& b) {
        const bool fa = settings.is_favourite(a.actor_id);
        const bool fb = settings.is_favourite(b.actor_id);
        if (fa != fb) return fa;
        return lower(a.handle()) < lower(b.handle());
    });
    list_->clear();
    labels_.clear();
    auto& styles = view::Styles::get();
    for (size_t i = 0; i < communities_.size(); ++i) {
        auto* item = list_->add_item();
        auto* name = lv_label_create(item);
        lv_obj_set_width(name, LV_PCT(100));
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(name, styles.fonts().item, 0);
        lv_obj_add_style(name, styles.text(), 0);
        lv_obj_set_height(name, lv_font_get_line_height(styles.fonts().item));
        labels_.push_back(name);

        const auto& community = communities_[i];
        auto* meta = lv_label_create(item);
        std::string info = lemmy::text::single_line(community.title);
        if (community.subscribers > 0) {
            info += " · " + lemmy::text::compact_number(community.subscribers) + " members";
        }
        lv_label_set_text(meta, info.c_str());
        lv_obj_set_width(meta, LV_PCT(100));
        lv_label_set_long_mode(meta, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(meta, styles.fonts().meta, 0);
        lv_obj_add_style(meta, styles.muted(), 0);
        lv_obj_set_height(meta, lv_font_get_line_height(styles.fonts().meta));
        update_row(i);
    }
    refresh_title();
    if (communities_.empty()) {
        set_status("You haven't joined any communities yet.\nOpen one and press m to join.");
        return;
    }
    set_status("");
    list_->select(0);
}

void SubscriptionsScreen::update_row(size_t index) {
    if (index >= labels_.size()) return;
    const auto& community = communities_[index];
    std::string text = community.handle();
    if (view_model().settings().is_favourite(community.actor_id)) text = "★ " + text;
    if (community.subscribed == lemmy::SubscribedState::NotSubscribed) text += "  (left)";
    if (community.subscribed == lemmy::SubscribedState::Pending) text += "  (pending)";
    lv_label_set_text(labels_[index], text.c_str());
}

void SubscriptionsScreen::toggle_selected() {
    const int index = list_->selected();
    if (index < 0 || index >= static_cast<int>(communities_.size()) || !host().client()) return;
    const auto community = communities_[static_cast<size_t>(index)];
    const bool follow = community.subscribed == lemmy::SubscribedState::NotSubscribed;
    host().client()->follow_community(
        community.id, follow,
        guarded([this, index, id = community.id, follow](lemmy::Result<lemmy::Community> result) {
            if (auto* error = std::get_if<lemmy::Error>(&result)) {
                host().toast("Couldn't " + std::string(follow ? "rejoin: " : "leave: ") + error->message,
                             ToastKind::Error);
                return;
            }
            if (index >= static_cast<int>(communities_.size()) || communities_[static_cast<size_t>(index)].id != id) return;
            auto& stored = communities_[static_cast<size_t>(index)];
            stored.subscribed = std::get<lemmy::Community>(result).subscribed;
            update_row(static_cast<size_t>(index));
            host().toast((follow ? "Rejoined " : "Left ") + stored.handle(), ToastKind::Success);
        }));
}

bool SubscriptionsScreen::handle_key(uint32_t key) {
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
        case LV_KEY_RIGHT: {
            const int index = list_->selected();
            if (index >= 0 && index < static_cast<int>(communities_.size())) {
                host().push(std::make_unique<FeedScreen>(host(), view_model(), assets(),
                                                         communities_[static_cast<size_t>(index)]));
            }
            return true;
        }
        case 'm':
            toggle_selected();
            return true;
        case 's': {
            const int index = list_->selected();
            if (index < 0 || index >= static_cast<int>(communities_.size())) return true;
            const auto community = communities_[static_cast<size_t>(index)];
            const bool now = view_model().settings().toggle_favourite(community.actor_id);
            host().save_settings();
            host().toast(now ? "★ " + community.handle() + " is a favourite" : "Removed from favourites",
                         ToastKind::Success);
            show_all();
            // Follow the community to its new place.
            for (size_t i = 0; i < communities_.size(); ++i) {
                if (communities_[i].id == community.id) list_->select(static_cast<int>(i));
            }
            return true;
        }
        case 'g':
            if (loading_) return true;
            communities_.clear();
            list_->clear();
            labels_.clear();
            loading_ = true;
            set_status("Loading...");
            load_page(1);
            return true;
        case LV_KEY_HOME:
            list_->select(0);
            return true;
        case LV_KEY_END:
            if (!communities_.empty()) list_->select(static_cast<int>(communities_.size()) - 1);
            return true;
        case 't':
            view_model().toggle_dark_mode();
            return true;
        default:
            return false;
    }
}

} // namespace screen
