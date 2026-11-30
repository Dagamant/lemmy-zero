/*
 * SPDX-License-Identifier: MIT
 */

#include "blocks_screen.h"

#include "list_labels.h"
#include "styles.h"

#include <algorithm>

namespace screen {

BlocksScreen::BlocksScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(host, view_model, assets) {
    init();
}

std::vector<view::widgets::HelpRow> BlocksScreen::help_rows() const {
    return {
        {"f x", "Move"},
        {"Enter / Del", "Unblock"},
        {"g", "Refresh"},
        {"Esc / z", "Back"},
    };
}

void BlocksScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectableList>(content);
    set_footer("f/x move  c unblock  z back  ? keys");
    rebuild();
}

void BlocksScreen::rebuild() {
    auto& styles = view::Styles::get();
    const int selected = list_->selected();
    list_->clear();
    rows_.clear();
    const auto& site = host().site();
    auto heading = [&](const std::string& text) {
        auto* item = list_->add_item();
        labels::add(item, text, styles.fonts().meta_bold, styles.muted(), false);
        rows_.push_back({Row::Kind::Heading, 0});
    };
    auto entry = [&](const std::string& text, Row::Kind kind, size_t index) {
        auto* item = list_->add_item();
        labels::add(item, text, styles.fonts().item, styles.text(), false);
        rows_.push_back({kind, index});
    };
    if (!site.blocked_people.empty()) {
        heading("Users");
        for (size_t i = 0; i < site.blocked_people.size(); ++i) {
            entry(site.blocked_people[i].handle(), Row::Kind::Person, i);
        }
    }
    if (!site.blocked_communities.empty()) {
        heading("Communities");
        for (size_t i = 0; i < site.blocked_communities.size(); ++i) {
            entry(site.blocked_communities[i].handle(), Row::Kind::Community, i);
        }
    }
    if (!site.blocked_instances.empty()) {
        heading("Instances");
        for (size_t i = 0; i < site.blocked_instances.size(); ++i) {
            entry(site.blocked_instances[i].domain, Row::Kind::Instance, i);
        }
    }
    if (rows_.empty()) {
        set_status("Nothing blocked.\nBlock users and communities from the m menu on a post or comment.");
        return;
    }
    set_status("");
    // Start on the first entry rather than a heading.
    list_->select(selected > 0 ? std::min(selected, static_cast<int>(list_->count()) - 1) : 1);
}

void BlocksScreen::unblock_selected() {
    const int index = list_->selected();
    if (busy_ || index < 0 || index >= static_cast<int>(rows_.size())) return;
    const auto row = rows_[static_cast<size_t>(index)];
    const auto& site = host().site();
    std::string name;
    int64_t id = 0;
    switch (row.kind) {
        case Row::Kind::Heading: return;
        case Row::Kind::Person:
            name = site.blocked_people[row.index].handle();
            id = site.blocked_people[row.index].id;
            break;
        case Row::Kind::Community:
            name = site.blocked_communities[row.index].handle();
            id = site.blocked_communities[row.index].id;
            break;
        case Row::Kind::Instance:
            name = site.blocked_instances[row.index].domain;
            id = site.blocked_instances[row.index].id;
            break;
    }
    picker_.open("Unblock " + name + "?", {"Cancel", "Unblock"}, 1, [this, row, id, name](int choice) {
        auto* client = host().client();
        if (choice != 1 || !client) return;
        busy_ = true;
        auto done = guarded([this, name](lemmy::Result<bool> result) {
            if (auto* error = std::get_if<lemmy::Error>(&result)) {
                busy_ = false;
                host().toast("Couldn't unblock: " + error->message, ToastKind::Error);
                return;
            }
            host().toast("Unblocked " + name, ToastKind::Success);
            host().refresh_site(guarded([this] {
                busy_ = false;
                rebuild();
            }));
        });
        if (row.kind == Row::Kind::Person) client->block_person(id, false, std::move(done));
        else if (row.kind == Row::Kind::Community) client->block_community(id, false, std::move(done));
        else client->block_instance(id, false, std::move(done));
    });
}

bool BlocksScreen::handle_key(uint32_t key) {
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
        case LV_KEY_RIGHT:
        case LV_KEY_DEL:
        case LV_KEY_BACKSPACE:
            unblock_selected();
            return true;
        case 'g':
            host().refresh_site(guarded([this] { rebuild(); }));
            return true;
        default:
            return false;
    }
}

} // namespace screen
