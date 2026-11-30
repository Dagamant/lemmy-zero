/*
 * SPDX-License-Identifier: MIT
 */

#include "filter_list_screen.h"

#include "list_labels.h"
#include "styles.h"
#include "text_composer_screen.h"

#include <algorithm>
#include <sstream>

namespace screen {

FilterListScreen::FilterListScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets,
                                   Kind kind)
    : BaseScreen(host, view_model, assets), kind_(kind) {
    init();
}

std::string FilterListScreen::title() const {
    return kind_ == Kind::Keywords ? "Filtered keywords" : "Filtered websites";
}

std::vector<view::widgets::HelpRow> FilterListScreen::help_rows() const {
    return {
        {"f x", "Move"},
        {"Enter / n", "Add (one per line)"},
        {"Del", "Remove the selected one"},
        {"Esc / z", "Back"},
    };
}

std::vector<std::string>& FilterListScreen::entries() {
    auto& settings = view_model().settings();
    return kind_ == Kind::Keywords ? settings.filter_keywords : settings.filter_sites;
}

void FilterListScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectableList>(content);
    set_footer("f/x move  c add  Del remove  z back  ? keys");
    rebuild(0);
}

void FilterListScreen::rebuild(int select) {
    auto& styles = view::Styles::get();
    list_->clear();
    auto* add_row = list_->add_item();
    labels::add(add_row, kind_ == Kind::Keywords ? "+ Add keywords" : "+ Add websites", styles.fonts().item,
                styles.accent(), false);
    labels::add(add_row,
                kind_ == Kind::Keywords ? "Posts with these words in the title or text are hidden."
                                        : "Links to these sites (and their subdomains) are hidden.",
                styles.fonts().meta, styles.muted());
    for (const auto& entry : entries()) {
        auto* row = list_->add_item();
        labels::add(row, entry, styles.fonts().item, styles.text(), false);
    }
    list_->select(std::clamp(select, 0, static_cast<int>(list_->count()) - 1));
}

void FilterListScreen::add() {
    TextComposerScreen::Options options;
    options.title = kind_ == Kind::Keywords ? "Add keywords" : "Add websites";
    options.placeholder = kind_ == Kind::Keywords ? "One keyword or phrase per line" : "One site per line, e.g. example.com";
    options.action = "Add";
    options.submit = [this](const std::string& text, TextComposerScreen::Done done) {
        std::istringstream lines(text);
        std::string line;
        auto& list = entries();
        while (std::getline(lines, line)) {
            const auto first = line.find_first_not_of(" \t");
            if (first == std::string::npos) continue;
            line = line.substr(first, line.find_last_not_of(" \t") - first + 1);
            if (std::find(list.begin(), list.end(), line) == list.end()) list.push_back(line);
        }
        host().save_settings();
        rebuild(static_cast<int>(list_->count()));
        done(nullptr);
    };
    host().push(std::make_unique<TextComposerScreen>(host(), view_model(), assets(), std::move(options)));
}

void FilterListScreen::remove_selected() {
    const int index = list_->selected() - 1;
    auto& list = entries();
    if (index < 0 || index >= static_cast<int>(list.size())) return;
    host().toast("Removed " + list[static_cast<size_t>(index)], ToastKind::Info);
    list.erase(list.begin() + index);
    host().save_settings();
    rebuild(index + 1);
}

bool FilterListScreen::handle_key(uint32_t key) {
    switch (key) {
        case 'j':
        case LV_KEY_DOWN:
            list_->move(1);
            return true;
        case 'k':
        case LV_KEY_UP:
            list_->move(-1);
            return true;
        case 'n':
            add();
            return true;
        case LV_KEY_ENTER:
        case LV_KEY_RIGHT:
            if (list_->selected() == 0) add();
            return true;
        case LV_KEY_DEL:
        case LV_KEY_BACKSPACE:
            remove_selected();
            return true;
        default:
            return false;
    }
}

} // namespace screen
