/*
 * SPDX-License-Identifier: MIT
 */

#include "settings_screen.h"

#include "blocks_screen.h"
#include "filter_list_screen.h"
#include "list_labels.h"
#include "post_actions.h"
#include "styles.h"

namespace screen {
namespace {

const char* name_of(int item) {
    static const char* names[] = {"Theme", "Feed at start", "Post sort", "Comment sort", "NSFW posts",
                                  "Hide read posts", "Filtered keywords", "Filtered websites",
                                  "Blocked users, communities, instances", "About"};
    return names[item];
}

std::string count_text(size_t count) {
    return count == 0 ? "None" : std::to_string(count);
}

} // namespace

SettingsScreen::SettingsScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(host, view_model, assets) {
    init();
}

std::vector<view::widgets::HelpRow> SettingsScreen::help_rows() const {
    return {
        {"f x", "Move"},
        {"Enter / c", "Change the setting"},
        {"Esc / z", "Back"},
    };
}

void SettingsScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectableList>(content);
    set_footer("f/x move  c change  z back  ? keys");
    rebuild();
}

void SettingsScreen::on_shown() {
    // Filter counts may have changed on a screen pushed from here.
    if (list_) {
        const int selected = list_->selected();
        rebuild();
        list_->select(selected);
    }
}

void SettingsScreen::rebuild() {
    auto& styles = view::Styles::get();
    list_->clear();
    values_.clear();
    items_ = {Item::Theme, Item::Feed, Item::Sort, Item::CommentSort, Item::Nsfw, Item::HideRead,
              Item::Keywords, Item::Sites};
    if (host().logged_in()) items_.push_back(Item::Blocks);
    items_.push_back(Item::About);
    for (auto item : items_) {
        auto* row = list_->add_item();
        lv_obj_set_style_pad_row(row, 0, 0);
        labels::add(row, name_of(static_cast<int>(item)), styles.fonts().item, styles.text(), false);
        values_.push_back(labels::add(row, value_of(item), styles.fonts().meta, styles.accent()));
    }
    list_->select(0);
}

std::string SettingsScreen::value_of(Item item) {
    const auto& settings = view_model().settings();
    switch (item) {
        case Item::Theme: return settings.dark_mode ? "Dark" : "Light";
        case Item::Feed: return lemmy::to_string(settings.listing);
        case Item::Sort: return lemmy::label(settings.post_sort);
        case Item::CommentSort: return lemmy::label(settings.comment_sort);
        case Item::Nsfw:
            switch (settings.nsfw) {
                case model::NsfwMode::Hide: return "Hide NSFW posts";
                case model::NsfwMode::Blur: return "Show posts, hide images until opened";
                case model::NsfwMode::Show: return "Show everything";
            }
            return "";
        case Item::HideRead: return settings.hide_read ? "On (logged in)" : "Off";
        case Item::Keywords: return count_text(settings.filter_keywords.size());
        case Item::Sites: return count_text(settings.filter_sites.size());
        case Item::Blocks: {
            const auto& site = host().site();
            return std::to_string(site.blocked_people.size()) + " users · " +
                   std::to_string(site.blocked_communities.size()) + " communities · " +
                   std::to_string(site.blocked_instances.size()) + " instances";
        }
        case Item::About: {
            std::string about = std::string("Lemmy Zero ") + lemmy::app_version();
            if (auto* client = host().client()) about += " · " + lemmy::instance_host(client->instance_url());
            if (!host().site().version.empty()) about += " (Lemmy " + host().site().version + ")";
            return about;
        }
    }
    return "";
}

void SettingsScreen::changed() {
    host().save_settings();
    for (size_t i = 0; i < items_.size() && i < values_.size(); ++i) {
        lv_label_set_text(values_[i], value_of(items_[i]).c_str());
    }
}

void SettingsScreen::activate(Item item) {
    auto& settings = view_model().settings();
    switch (item) {
        case Item::Theme:
            view_model().toggle_dark_mode();
            settings.dark_mode = view_model().is_dark_mode();
            changed();
            break;
        case Item::Feed: {
            std::vector<lemmy::ListingType> feeds = {lemmy::ListingType::Local, lemmy::ListingType::All};
            if (host().logged_in()) feeds.insert(feeds.begin(), lemmy::ListingType::Subscribed);
            std::vector<std::string> options;
            int current = 0;
            for (size_t i = 0; i < feeds.size(); ++i) {
                options.emplace_back(lemmy::to_string(feeds[i]));
                if (feeds[i] == settings.listing) current = static_cast<int>(i);
            }
            picker_.open("Feed at start", options, current, [this, feeds](int choice) {
                view_model().settings().listing = feeds[static_cast<size_t>(choice)];
                changed();
            });
            break;
        }
        case Item::Sort: {
            std::vector<std::string> options;
            int current = 0;
            for (size_t i = 0; i < lemmy::post_sorts().size(); ++i) {
                options.emplace_back(lemmy::label(lemmy::post_sorts()[i]));
                if (lemmy::post_sorts()[i] == settings.post_sort) current = static_cast<int>(i);
            }
            picker_.open("Post sort", options, current, [this](int choice) {
                view_model().settings().post_sort = lemmy::post_sorts()[static_cast<size_t>(choice)];
                changed();
            });
            break;
        }
        case Item::CommentSort: {
            std::vector<std::string> options;
            int current = 0;
            for (size_t i = 0; i < lemmy::comment_sorts().size(); ++i) {
                options.emplace_back(lemmy::label(lemmy::comment_sorts()[i]));
                if (lemmy::comment_sorts()[i] == settings.comment_sort) current = static_cast<int>(i);
            }
            picker_.open("Comment sort", options, current, [this](int choice) {
                view_model().settings().comment_sort = lemmy::comment_sorts()[static_cast<size_t>(choice)];
                changed();
            });
            break;
        }
        case Item::Nsfw:
            picker_.open("NSFW posts", {"Hide them", "Hide images until opened", "Show everything"},
                         static_cast<int>(settings.nsfw), [this](int choice) {
                view_model().settings().nsfw = static_cast<model::NsfwMode>(choice);
                changed();
            });
            break;
        case Item::HideRead:
            settings.hide_read = !settings.hide_read;
            changed();
            break;
        case Item::Keywords:
            host().push(std::make_unique<FilterListScreen>(host(), view_model(), assets(),
                                                           FilterListScreen::Kind::Keywords));
            break;
        case Item::Sites:
            host().push(std::make_unique<FilterListScreen>(host(), view_model(), assets(),
                                                           FilterListScreen::Kind::Sites));
            break;
        case Item::Blocks:
            host().push(std::make_unique<BlocksScreen>(host(), view_model(), assets()));
            break;
        case Item::About:
            break;
    }
}

bool SettingsScreen::handle_key(uint32_t key) {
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
        case LV_KEY_ENTER:
        case LV_KEY_RIGHT: {
            const int index = list_->selected();
            if (index >= 0 && index < static_cast<int>(items_.size())) activate(items_[static_cast<size_t>(index)]);
            return true;
        }
        default:
            return false;
    }
}

} // namespace screen
