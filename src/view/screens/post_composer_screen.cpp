/*
 * SPDX-License-Identifier: MIT
 */

#include "post_composer_screen.h"

#include "file_picker_screen.h"
#include "image_box.h"
#include "styles.h"
#include "text.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace screen {
namespace {

constexpr int kCaptionWidth = 62;
constexpr uint32_t kMaxTitle = 200;
constexpr uint32_t kMaxBody = 10000;
const char* kFooter = "Tab/arrows field  Enter choose  Esc cancel  ? keys";

std::string trim(const std::string& text) {
    const auto begin = text.find_first_not_of(" \n\t");
    if (begin == std::string::npos) return {};
    const auto end = text.find_last_not_of(" \n\t");
    return text.substr(begin, end - begin + 1);
}

bool looks_like_url(const std::string& text) {
    return text.rfind("http://", 0) == 0 || text.rfind("https://", 0) == 0;
}

} // namespace

PostComposerScreen::PostComposerScreen(Host& host,
                                       viewmodel::BaseViewModel& view_model,
                                       app::AssetManager& assets,
                                       std::optional<lemmy::Community> community,
                                       OnDone on_done)
    : PostComposerScreen(host, view_model, assets, std::move(community), std::nullopt, std::move(on_done)) {}

std::unique_ptr<PostComposerScreen> PostComposerScreen::edit(Host& host,
                                                             viewmodel::BaseViewModel& view_model,
                                                             app::AssetManager& assets,
                                                             const lemmy::Post& post,
                                                             OnDone on_done) {
    return std::unique_ptr<PostComposerScreen>(
        new PostComposerScreen(host, view_model, assets, post.community, post, std::move(on_done)));
}

PostComposerScreen::PostComposerScreen(Host& host,
                                       viewmodel::BaseViewModel& view_model,
                                       app::AssetManager& assets,
                                       std::optional<lemmy::Community> community,
                                       std::optional<lemmy::Post> editing,
                                       OnDone on_done)
    : BaseScreen(host, view_model, assets),
      community_(std::move(community)),
      editing_(std::move(editing)),
      community_fixed_(community_.has_value()),
      on_done_(std::move(on_done)) {
    if (editing_) nsfw_ = editing_->nsfw;
    init();
}

std::string PostComposerScreen::title() const {
    if (editing_) return "Edit post";
    return community_ ? "New post in " + community_->handle() : "New post";
}

bool PostComposerScreen::accepts_text() const {
    // Letters type in the text boxes; elsewhere f/x/z/c stay arrows.
    return focused_ == kTitle || focused_ == kLink || focused_ == kBody;
}

std::vector<view::widgets::HelpRow> PostComposerScreen::help_rows() const {
    return {
        {"Tab / Shift+Tab", "Next / previous field"},
        {"Up / Down", "Move between fields (cursor in Body)"},
        {"Enter", "Choose: community, image, NSFW, Post"},
        {"Del on Image", "Remove the chosen image"},
        {"Sym+key", "Symbols printed in blue"},
        {"Esc", "Cancel (asks first)"},
    };
}

lv_obj_t* PostComposerScreen::make_row(lv_obj_t* parent, const char* caption) {
    auto& styles = view::Styles::get();
    auto* row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 4, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    if (caption) {
        auto* label = lv_label_create(row);
        lv_label_set_text(label, caption);
        lv_obj_set_width(label, kCaptionWidth);
        lv_obj_set_style_text_font(label, styles.fonts().meta, 0);
        lv_obj_add_style(label, styles.muted(), 0);
    }
    rows_.push_back(row);
    return row;
}

lv_obj_t* PostComposerScreen::make_button(lv_obj_t* parent, const std::string& text, lv_obj_t** label) {
    auto& styles = view::Styles::get();
    auto* button = lv_obj_create(parent);
    lv_obj_remove_style_all(button);
    lv_obj_set_height(button, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_flex_flow(button, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(button, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(button, 4, 0);
    lv_obj_set_style_pad_hor(button, 5, 0);
    lv_obj_set_style_pad_ver(button, 3, 0);
    lv_obj_set_style_radius(button, 3, 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, styles.colors().border, 0);
    lv_obj_set_style_bg_color(button, styles.colors().primary, 0);
    lv_obj_clear_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    *label = lv_label_create(button);
    lv_label_set_text(*label, text.c_str());
    lv_obj_set_flex_grow(*label, 1);
    lv_label_set_long_mode(*label, LV_LABEL_LONG_DOT);
    lv_obj_set_height(*label, lv_font_get_line_height(styles.fonts().body));
    lv_obj_set_style_text_font(*label, styles.fonts().body, 0);
    lv_obj_set_style_text_color(*label, styles.colors().text, 0);
    return button;
}

void PostComposerScreen::build_content(lv_obj_t* content) {
    scroller_ = lv_obj_create(content);
    lv_obj_remove_style_all(scroller_);
    lv_obj_set_size(scroller_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(scroller_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(scroller_, 4, 0);
    lv_obj_set_style_pad_row(scroller_, 4, 0);
    lv_obj_set_scrollbar_mode(scroller_, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_clear_flag(scroller_, LV_OBJ_FLAG_CLICKABLE);

    auto* community_row = make_row(scroller_, "Community");
    community_button_ = make_button(community_row, "", &community_label_);

    auto* title_row = make_row(scroller_, "Title");
    title_ = std::make_unique<view::widgets::TextField>(title_row, "Required", 0, kMaxTitle);
    lv_obj_set_width(title_->obj(), 1);
    lv_obj_set_flex_grow(title_->obj(), 1);

    auto* link_row = make_row(scroller_, "Link");
    link_ = std::make_unique<view::widgets::TextField>(link_row, "Optional, https://...", 0, 512);
    lv_obj_set_width(link_->obj(), 1);
    lv_obj_set_flex_grow(link_->obj(), 1);

    auto* image_row = make_row(scroller_, "Image");
    image_button_ = make_button(image_row, "", &image_label_);

    auto* body_row = make_row(scroller_, "Body");
    lv_obj_set_flex_align(body_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    body_ = std::make_unique<view::widgets::TextField>(body_row, "Optional text (Markdown)", 56, kMaxBody);
    lv_obj_set_width(body_->obj(), 1);
    lv_obj_set_flex_grow(body_->obj(), 1);

    auto* nsfw_row = make_row(scroller_, "NSFW");
    nsfw_button_ = make_button(nsfw_row, "", &nsfw_label_);

    auto* submit_row = make_row(scroller_, nullptr);
    lv_obj_set_flex_align(submit_row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    submit_button_ = make_button(submit_row, editing_ ? "Save changes" : "Post", &submit_label_);
    lv_obj_set_flex_grow(submit_button_, 0);
    lv_obj_set_width(submit_button_, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(submit_label_, 0);
    lv_obj_set_width(submit_label_, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(submit_button_, 14, 0);

    if (editing_) {
        title_->set_text(editing_->name);
        link_->set_text(editing_->url);
        body_->set_text(editing_->body);
    }
    set_footer(kFooter);
    update_rows();
    focus(community_ ? kTitle : kCommunity);
}

bool PostComposerScreen::row_visible(int row) const {
    if (row == kCommunity) return true;
    if (row == kLink) return image_path_.empty();
    return true;
}

void PostComposerScreen::update_rows() {
    auto& styles = view::Styles::get();
    if (community_) {
        lv_label_set_text(community_label_, community_->handle().c_str());
        lv_obj_set_style_text_color(community_label_, styles.colors().text, 0);
    } else {
        lv_label_set_text(community_label_, "Choose... (Enter)");
        lv_obj_set_style_text_color(community_label_, styles.colors().text_disabled, 0);
    }

    if (image_path_.empty()) {
        lv_label_set_text(image_label_, "Choose from device... (Enter)");
        lv_obj_set_style_text_color(image_label_, styles.colors().text_disabled, 0);
        if (thumb_) {
            lv_obj_delete(thumb_);
            thumb_ = nullptr;
        }
        lv_obj_remove_flag(rows_[kLink], LV_OBJ_FLAG_HIDDEN);
    } else {
        const auto name = std::filesystem::path(image_path_).filename().string();
        lv_label_set_text(image_label_, name.c_str());
        lv_obj_set_style_text_color(image_label_, styles.colors().text, 0);
        if (!thumb_) {
            thumb_ = view::widgets::image_box_create(image_button_, 28, 28);
            lv_obj_move_to_index(thumb_, 0);
            view::widgets::image_box_load(thumb_, host().images(), {"file://" + image_path_},
                                          {lemmy::image::Fit::Cover, false, false});
        }
        lv_obj_add_flag(rows_[kLink], LV_OBJ_FLAG_HIDDEN);
    }

    lv_label_set_text(nsfw_label_, nsfw_ ? "Yes: marked NSFW (Enter)" : "No (Enter to mark NSFW)");
}

void PostComposerScreen::focus(int row) {
    auto& styles = view::Styles::get();
    focused_ = row;
    title_->set_focused(row == kTitle);
    link_->set_focused(row == kLink);
    body_->set_focused(row == kBody);
    auto style_button = [&](lv_obj_t* button, bool focused, bool filled) {
        lv_obj_set_style_border_color(button, focused ? styles.colors().primary : styles.colors().border, 0);
        lv_obj_set_style_border_width(button, focused ? 2 : 1, 0);
        lv_obj_set_style_bg_opa(button, filled && focused ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    };
    style_button(community_button_, row == kCommunity, false);
    style_button(image_button_, row == kImage, false);
    style_button(nsfw_button_, row == kNsfw, false);
    style_button(submit_button_, row == kSubmit, true);
    lv_obj_set_style_text_color(submit_label_, row == kSubmit ? styles.colors().background : styles.colors().text, 0);
    lv_obj_scroll_to_view(rows_[static_cast<size_t>(row)], LV_ANIM_OFF);
}

void PostComposerScreen::move_focus(int step) {
    int row = focused_;
    for (int i = 0; i < kRowCount; ++i) {
        row = (row + step + kRowCount) % kRowCount;
        if (row_visible(row)) break;
    }
    focus(row);
}

void PostComposerScreen::pick_community() {
    if (community_fixed_) {
        host().toast(editing_ ? "A post's community can't be changed" : "Posting in " + community_->handle(),
                     ToastKind::Info);
        return;
    }
    const auto& follows = host().site().follows;
    if (follows.empty()) {
        host().toast("Join a community first, or open its feed and press n", ToastKind::Info);
        return;
    }
    auto sorted = follows;
    std::sort(sorted.begin(), sorted.end(), [](const lemmy::Community& a, const lemmy::Community& b) {
        auto lower = [](std::string s) {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
            return s;
        };
        return lower(a.handle()) < lower(b.handle());
    });
    std::vector<std::string> options;
    int current = 0;
    for (size_t i = 0; i < sorted.size(); ++i) {
        options.push_back(sorted[i].handle());
        if (community_ && sorted[i].id == community_->id) current = static_cast<int>(i);
    }
    picker_.open("Post in", options, current, [this, sorted](int choice) {
        community_ = sorted[static_cast<size_t>(choice)];
        update_rows();
        refresh_title();
        focus(kTitle);
    });
}

void PostComposerScreen::pick_image() {
    host().push(std::make_unique<FilePickerScreen>(host(), view_model(), assets(),
                                                   guarded([this](const std::string& path) {
                                                       image_path_ = path;
                                                       update_rows();
                                                       focus(kImage);
                                                   })));
}

void PostComposerScreen::activate() {
    switch (focused_) {
        case kCommunity:
            pick_community();
            break;
        case kImage:
            pick_image();
            break;
        case kNsfw:
            nsfw_ = !nsfw_;
            update_rows();
            break;
        case kSubmit:
            submit();
            break;
        default:
            move_focus(1);
            break;
    }
}

void PostComposerScreen::submit() {
    if (!community_) {
        host().toast("Choose a community", ToastKind::Warning);
        focus(kCommunity);
        return;
    }
    if (trim(title_->text()).empty()) {
        host().toast("Add a title", ToastKind::Warning);
        focus(kTitle);
        return;
    }
    const auto link = trim(link_->text());
    if (image_path_.empty() && !link.empty() && !looks_like_url(link)) {
        host().toast("The link must start with https://", ToastKind::Warning);
        focus(kLink);
        return;
    }
    auto* client = host().client();
    if (!client) return;

    busy_ = true;
    set_footer("please wait...");
    if (image_path_.empty()) {
        lv_label_set_text(submit_label_, editing_ ? "Saving..." : "Posting...");
        create_or_update(link);
        return;
    }
    lv_label_set_text(submit_label_, "Uploading image...");
    client->upload_image(image_path_, guarded([this](lemmy::Result<lemmy::UploadedImage> result) {
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            busy_ = false;
            set_footer(kFooter);
            lv_label_set_text(submit_label_, editing_ ? "Save changes" : "Post");
            host().toast("Upload failed: " + error->message, ToastKind::Error);
            return;
        }
        lv_label_set_text(submit_label_, editing_ ? "Saving..." : "Posting...");
        create_or_update(std::get<lemmy::UploadedImage>(result).url);
    }));
}

void PostComposerScreen::create_or_update(const std::string& url) {
    lemmy::PostDraft draft;
    draft.community_id = community_->id;
    draft.name = trim(title_->text());
    draft.url = url;
    draft.body = trim(body_->text());
    draft.nsfw = nsfw_;
    auto done = guarded([this](lemmy::Result<lemmy::Post> result) {
        busy_ = false;
        set_footer(kFooter);
        lv_label_set_text(submit_label_, editing_ ? "Save changes" : "Post");
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            host().toast(error->message, ToastKind::Error);
            return;
        }
        const auto& post = std::get<lemmy::Post>(result);
        host().toast(editing_ ? "Post updated" : "Posted", ToastKind::Success);
        // Pop first: on_done may open a screen (navigation runs in order).
        host().pop();
        if (on_done_) on_done_(post);
    });
    if (editing_) {
        host().client()->edit_post(editing_->id, draft, std::move(done));
    } else {
        host().client()->create_post(draft, std::move(done));
    }
}

bool PostComposerScreen::dirty() const {
    if (!image_path_.empty()) return true;
    if (editing_) {
        return trim(title_->text()) != trim(editing_->name) || trim(link_->text()) != trim(editing_->url) ||
               trim(body_->text()) != trim(editing_->body) || nsfw_ != editing_->nsfw;
    }
    return !trim(title_->text()).empty() || !trim(link_->text()).empty() || !trim(body_->text()).empty();
}

bool PostComposerScreen::handle_key(uint32_t key) {
    if (busy_) return true;
    if (picker_.is_open()) return picker_.handle_key(key);

    switch (key) {
        case LV_KEY_ESC:
            if (!dirty()) return false;
            picker_.open(editing_ ? "Discard your changes?" : "Discard this post?", {"Keep editing", "Discard"}, 0,
                         [this](int choice) {
                             if (choice == 1) host().pop();
                         });
            return true;
        case LV_KEY_NEXT:
            move_focus(1);
            return true;
        case LV_KEY_PREV:
            move_focus(-1);
            return true;
        default:
            break;
    }

    view::widgets::TextField* field = focused_ == kTitle ? title_.get()
                                      : focused_ == kLink ? link_.get()
                                      : focused_ == kBody ? body_.get()
                                                          : nullptr;
    if (field == body_.get() && (key == LV_KEY_DOWN || key == LV_KEY_UP)) {
        // Past the first or last line, move to the next field.
        const auto before = lv_textarea_get_cursor_pos(body_->obj());
        body_->handle_key(key);
        if (lv_textarea_get_cursor_pos(body_->obj()) == before) move_focus(key == LV_KEY_DOWN ? 1 : -1);
        return true;
    }
    if (field) {
        if (field->handle_key(key)) return true;
        // One-line fields leave Up/Down/Enter for moving between fields.
        if (key == LV_KEY_DOWN || key == LV_KEY_ENTER) {
            move_focus(1);
            return true;
        }
        if (key == LV_KEY_UP) {
            move_focus(-1);
            return true;
        }
        return true;
    }

    switch (key) {
        case LV_KEY_DOWN:
            move_focus(1);
            return true;
        case LV_KEY_UP:
            move_focus(-1);
            return true;
        case LV_KEY_ENTER:
        case LV_KEY_RIGHT:
            activate();
            return true;
        case LV_KEY_BACKSPACE:
        case LV_KEY_DEL:
            if (focused_ == kImage && !image_path_.empty()) {
                image_path_.clear();
                update_rows();
                focus(kImage);
            }
            return true;
        case LV_KEY_LEFT:
            return true;  // stay; Esc leaves
        default:
            return true;
    }
}

} // namespace screen
