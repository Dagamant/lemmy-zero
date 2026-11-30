/*
 * SPDX-License-Identifier: MIT
 */

#include "community_info_screen.h"

#include "feed_screen.h"
#include "list_labels.h"
#include "post_actions.h"
#include "profile_screen.h"
#include "styles.h"
#include "text.h"

namespace screen {

CommunityInfoScreen::CommunityInfoScreen(Host& host, viewmodel::BaseViewModel& view_model,
                                         app::AssetManager& assets, lemmy::Community community)
    : BaseScreen(host, view_model, assets), community_(std::move(community)) {
    init();
}

std::string CommunityInfoScreen::title() const {
    return "About " + community_.handle();
}

std::vector<view::widgets::HelpRow> CommunityInfoScreen::help_rows() const {
    return {
        {"f x  Space b", "Move, page down / up"},
        {"Enter / c", "Open the feed, or a moderator's profile"},
        {"m  s", "Join / leave, favourite"},
        {"g  t", "Refresh / light-dark"},
        {"Esc / z", "Back"},
    };
}

void CommunityInfoScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectableList>(content);
    set_footer("f/x move  c open  m join  s favourite  z back  ? keys");
    reload();
}

void CommunityInfoScreen::reload() {
    auto* client = host().client();
    if (!client) return;
    list_->clear();
    counts_label_ = nullptr;
    set_status("Loading...");
    client->get_community(community_.id, guarded([this](lemmy::Result<lemmy::CommunityDetails> result) {
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            set_status("Couldn't load the community.\n" + error->message + "\nPress g to retry.", true);
            return;
        }
        details_ = std::get<lemmy::CommunityDetails>(result);
        community_ = details_.community;
        loaded_ = true;
        refresh_title();
        show();
    }));
}

std::string CommunityInfoScreen::counts_text() const {
    std::string text = lemmy::text::compact_number(community_.subscribers) + " members";
    if (details_.users_active_month > 0) {
        text += " · " + lemmy::text::compact_number(details_.users_active_month) + " active this month";
    }
    text += " · " + lemmy::text::compact_number(details_.posts) + " posts · " +
            lemmy::text::compact_number(details_.comments) + " comments";
    switch (community_.subscribed) {
        case lemmy::SubscribedState::Subscribed: text += " · Joined"; break;
        case lemmy::SubscribedState::Pending: text += " · Join pending"; break;
        case lemmy::SubscribedState::NotSubscribed: break;
    }
    return text;
}

void CommunityInfoScreen::show() {
    auto& styles = view::Styles::get();
    set_status("");
    list_->clear();

    auto* header = list_->add_item();
    lv_obj_set_style_pad_row(header, 2, 0);
    labels::add(header, community_.title.empty() ? community_.name : community_.title, styles.fonts().title,
                styles.text());
    std::string handle = community_.handle();
    if (view_model().settings().is_favourite(community_.actor_id)) handle = "★ " + handle;
    if (community_.nsfw) handle += " · NSFW";
    if (!details_.published.empty()) handle += " · created " + lemmy::text::format_age(details_.published) + " ago";
    labels::add(header, handle, styles.fonts().meta, styles.accent(), false);
    counts_label_ = labels::add(header, counts_text(), styles.fonts().meta, styles.muted());
    labels::add(header, "Enter: open the feed", styles.fonts().meta, styles.muted(), false);

    if (!community_.description.empty()) {
        auto* item = list_->add_item();
        labels::add(item, lemmy::text::markdown_to_plain(community_.description), styles.fonts().body, styles.text());
    }

    first_moderator_item_ = list_->count();
    if (!details_.moderators.empty()) {
        auto* title = list_->add_item();
        labels::add(title, "Moderators", styles.fonts().meta_bold, styles.muted(), false);
        first_moderator_item_ = list_->count();
        for (const auto& moderator : details_.moderators) {
            auto* item = list_->add_item();
            labels::add(item, moderator.handle(), styles.fonts().item, styles.text(), false);
        }
    }
    list_->select(0);
}

void CommunityInfoScreen::toggle_subscription() {
    if (!actions::require_login(host(), "join communities") || subscribing_ || !loaded_) return;
    auto* client = host().client();
    if (!client) return;
    const bool follow = community_.subscribed == lemmy::SubscribedState::NotSubscribed;
    subscribing_ = true;
    client->follow_community(community_.id, follow, guarded([this, follow](lemmy::Result<lemmy::Community> result) {
        subscribing_ = false;
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            host().toast("Couldn't " + std::string(follow ? "join: " : "leave: ") + error->message, ToastKind::Error);
            return;
        }
        const auto& updated = std::get<lemmy::Community>(result);
        community_.subscribed = updated.subscribed;
        if (updated.subscribers > 0) community_.subscribers = updated.subscribers;
        if (counts_label_) lv_label_set_text(counts_label_, counts_text().c_str());
        host().toast((follow ? "Joined " : "Left ") + community_.handle(), ToastKind::Success);
    }));
}

bool CommunityInfoScreen::handle_key(uint32_t key) {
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
            const int selected = list_->selected();
            if (selected == 0) {
                host().push(std::make_unique<FeedScreen>(host(), view_model(), assets(), community_));
            } else if (loaded_ && selected >= static_cast<int>(first_moderator_item_)) {
                const size_t index = static_cast<size_t>(selected) - first_moderator_item_;
                if (index < details_.moderators.size()) {
                    host().push(std::make_unique<ProfileScreen>(host(), view_model(), assets(),
                                                                details_.moderators[index]));
                }
            }
            return true;
        }
        case 'm':
            toggle_subscription();
            return true;
        case 's': {
            if (!loaded_) return true;
            const bool now = view_model().settings().toggle_favourite(community_.actor_id);
            host().save_settings();
            host().toast(now ? "Added to favourites" : "Removed from favourites", ToastKind::Success);
            show();
            return true;
        }
        case 'g':
            reload();
            return true;
        case 't':
            view_model().toggle_dark_mode();
            return true;
        default:
            return false;
    }
}

} // namespace screen
