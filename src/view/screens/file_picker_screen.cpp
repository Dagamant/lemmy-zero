/*
 * SPDX-License-Identifier: MIT
 */

#include "file_picker_screen.h"

#include "image_box.h"
#include "styles.h"
#include "text.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <system_error>

namespace screen {
namespace {

namespace fs = std::filesystem;

constexpr int kListWidth = 178;
constexpr uint32_t kPreviewDelayMs = 150;  // wait for the selection to settle
constexpr size_t kMaxEntries = 500;

std::string last_dir;  // remembered between pickers

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::string default_dir() {
    if (!last_dir.empty()) {
        std::error_code ec;
        if (fs::is_directory(last_dir, ec)) return last_dir;
    }
    const char* home = std::getenv("HOME");
    const std::string base = home && *home ? home : "/";
    std::error_code ec;
    for (const char* sub : {"Pictures", "pictures", "Images"}) {
        const auto candidate = fs::path(base) / sub;
        if (fs::is_directory(candidate, ec)) return candidate.string();
    }
    return base;
}

std::string size_text(uintmax_t bytes) {
    char buffer[32];
    if (bytes >= 1024 * 1024) {
        std::snprintf(buffer, sizeof(buffer), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    } else {
        std::snprintf(buffer, sizeof(buffer), "%ju KB", (bytes + 1023) / 1024);
    }
    return buffer;
}

} // namespace

bool FilePickerScreen::is_image_name(const std::string& name) {
    const auto dot = name.rfind('.');
    if (dot == std::string::npos) return false;
    const auto ext = lower(name.substr(dot + 1));
    return ext == "jpg" || ext == "jpeg" || ext == "png" || ext == "webp" || ext == "gif";
}

FilePickerScreen::FilePickerScreen(Host& host,
                                   viewmodel::BaseViewModel& view_model,
                                   app::AssetManager& assets,
                                   OnPick on_pick)
    : BaseScreen(host, view_model, assets), on_pick_(std::move(on_pick)) {
    init();
}

FilePickerScreen::~FilePickerScreen() {
    if (preview_timer_) lv_timer_delete(preview_timer_);
}

std::string FilePickerScreen::title() const {
    const auto name = fs::path(dir_).filename().string();
    return "Pick image · " + (name.empty() ? dir_ : name);
}

std::vector<view::widgets::HelpRow> FilePickerScreen::help_rows() const {
    return {
        {"f x  Space b", "Move, page down / up"},
        {"Enter / c", "Open folder, or choose image"},
        {"z / Backspace", "Up one folder"},
        {"Home  End", "First / last"},
        {"Esc", "Cancel"},
    };
}

void FilePickerScreen::build_content(lv_obj_t* content) {
    auto& styles = view::Styles::get();
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_ROW);

    auto* list_holder = lv_obj_create(content);
    lv_obj_remove_style_all(list_holder);
    lv_obj_set_size(list_holder, kListWidth, LV_PCT(100));
    lv_obj_clear_flag(list_holder, LV_OBJ_FLAG_SCROLLABLE);
    list_ = std::make_unique<view::widgets::SelectableList>(list_holder);
    list_->set_on_selection_changed([this](int) {
        // Decoding a photo takes a moment; don't start one per key press.
        if (preview_timer_) lv_timer_delete(preview_timer_);
        preview_timer_ = lv_timer_create(
            [](lv_timer_t* timer) {
                auto* self = static_cast<FilePickerScreen*>(lv_timer_get_user_data(timer));
                self->preview_timer_ = nullptr;
                lv_timer_delete(timer);
                self->show_preview();
            },
            kPreviewDelayMs, this);
    });

    preview_area_ = lv_obj_create(content);
    lv_obj_remove_style_all(preview_area_);
    lv_obj_set_height(preview_area_, LV_PCT(100));
    lv_obj_set_flex_grow(preview_area_, 1);
    lv_obj_set_flex_flow(preview_area_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(preview_area_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(preview_area_, 4, 0);
    lv_obj_set_style_pad_row(preview_area_, 3, 0);
    lv_obj_clear_flag(preview_area_, LV_OBJ_FLAG_SCROLLABLE);

    caption_ = lv_label_create(preview_area_);
    lv_obj_set_width(caption_, LV_PCT(100));
    lv_label_set_long_mode(caption_, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(caption_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(caption_, styles.fonts().meta, 0);
    lv_obj_add_style(caption_, styles.muted(), 0);

    set_footer("f/x move  c open/choose  z up  Esc cancel  ? keys");
    open_dir(default_dir());
}

void FilePickerScreen::open_dir(const std::string& dir, const std::string& select_name) {
    std::error_code ec;
    std::vector<Entry> dirs;
    std::vector<Entry> files;
    for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename().string();
        if (name.empty() || name[0] == '.') continue;
        std::error_code entry_ec;
        if (it->is_directory(entry_ec)) {
            dirs.push_back({name, true, 0});
        } else if (is_image_name(name)) {
            files.push_back({name, false, it->file_size(entry_ec)});
        }
        if (dirs.size() + files.size() >= kMaxEntries) break;
    }
    if (ec && dirs.empty() && files.empty()) {
        host().toast("Can't open " + dir + ": " + ec.message(), ToastKind::Error);
        if (!dir_.empty()) return;
    }
    auto by_name = [](const Entry& a, const Entry& b) { return lower(a.name) < lower(b.name); };
    std::sort(dirs.begin(), dirs.end(), by_name);
    std::sort(files.begin(), files.end(), by_name);

    dir_ = dir;
    last_dir = dir;
    entries_.clear();
    if (fs::path(dir).has_parent_path() && fs::path(dir) != fs::path(dir).root_path()) {
        entries_.push_back({"..", true, 0});
    }
    entries_.insert(entries_.end(), dirs.begin(), dirs.end());
    entries_.insert(entries_.end(), files.begin(), files.end());

    auto& styles = view::Styles::get();
    list_->clear();
    // Start on the first image (else the first folder), not on "Up".
    int select = 0;
    if (select_name.empty() && !files.empty()) {
        select = static_cast<int>(entries_.size() - files.size());
    } else if (entries_.size() > 1 && entries_[0].name == "..") {
        select = 1;
    }
    for (size_t i = 0; i < entries_.size(); ++i) {
        const auto& entry = entries_[i];
        auto* item = list_->add_item();
        lv_obj_set_style_pad_ver(item, 1, 0);
        auto* label = lv_label_create(item);
        const std::string text = entry.directory ? (entry.name == ".." ? "‹ Up" : entry.name + "/") : entry.name;
        lv_label_set_text(label, text.c_str());
        lv_obj_set_width(label, LV_PCT(100));
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_height(label, lv_font_get_line_height(styles.fonts().body));
        lv_obj_set_style_text_font(label, styles.fonts().body, 0);
        lv_obj_add_style(label, entry.directory ? styles.accent() : styles.text(), 0);
        if (!select_name.empty() && entry.name == select_name) select = static_cast<int>(i);
    }
    refresh_title();
    if (entries_.empty()) {
        lv_label_set_text(caption_, "No images or folders here.\nz goes up a folder.");
        if (preview_) {
            lv_obj_delete(preview_);
            preview_ = nullptr;
        }
        return;
    }
    list_->select(select);
    show_preview();
}

void FilePickerScreen::show_preview() {
    if (preview_) {
        lv_obj_delete(preview_);
        preview_ = nullptr;
    }
    const int index = list_->selected();
    if (index < 0 || index >= static_cast<int>(entries_.size())) return;
    const auto& entry = entries_[static_cast<size_t>(index)];
    if (entry.directory) {
        lv_label_set_text(caption_, entry.name == ".." ? "Up one folder" : "Folder\nEnter to open");
        return;
    }
    lv_label_set_text(caption_, (entry.name + "\n" + size_text(entry.size)).c_str());

    lv_obj_update_layout(preview_area_);
    const int width = lv_obj_get_content_width(preview_area_);
    const int height = lv_obj_get_content_height(preview_area_) - lv_font_get_line_height(view::Styles::get().fonts().meta) * 2 - 6;
    preview_ = view::widgets::image_box_create(preview_area_, width, std::max(40, height));
    lv_obj_move_to_index(preview_, 0);
    view::widgets::ImageBoxOptions options;
    options.fit = lemmy::image::Fit::Contain;
    options.shrink_to_image = true;
    view::widgets::image_box_set_message(preview_, "Loading...");
    const auto path = (fs::path(dir_) / entry.name).string();
    view::widgets::image_box_load(preview_, host().images(), {"file://" + path}, options);
}

void FilePickerScreen::activate() {
    const int index = list_->selected();
    if (index < 0 || index >= static_cast<int>(entries_.size())) return;
    const auto entry = entries_[static_cast<size_t>(index)];
    if (entry.name == "..") {
        go_up();
        return;
    }
    const auto path = (fs::path(dir_) / entry.name).string();
    if (entry.directory) {
        open_dir(path);
        return;
    }
    if (on_pick_) on_pick_(path);
    host().pop();
}

void FilePickerScreen::go_up() {
    const fs::path current(dir_);
    if (current == current.root_path() || !current.has_parent_path()) return;
    open_dir(current.parent_path().string(), current.filename().string());
}

bool FilePickerScreen::handle_key(uint32_t key) {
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
        case LV_KEY_HOME:
            list_->select(0);
            return true;
        case LV_KEY_END:
            if (!entries_.empty()) list_->select(static_cast<int>(entries_.size()) - 1);
            return true;
        case LV_KEY_ENTER:
        case LV_KEY_RIGHT:
            activate();
            return true;
        case LV_KEY_LEFT:
        case LV_KEY_BACKSPACE:
            go_up();
            return true;
        default:
            return false;
    }
}

} // namespace screen
