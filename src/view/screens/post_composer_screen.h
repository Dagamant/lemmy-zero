/*
 * SPDX-License-Identifier: MIT
 *
 * Create or edit a post: community, title, link or an image from the
 * device, body text and NSFW flag. Images are uploaded to the instance
 * first and the post links to them.
 */

#pragma once

#include "base_screen.h"
#include "picker_popup.h"
#include "text_field.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace screen {

class PostComposerScreen : public BaseScreen {
public:
    using OnDone = std::function<void(const lemmy::Post& post)>;

    // New post. With `community` set it is fixed; otherwise the user picks
    // one of their subscriptions.
    PostComposerScreen(Host& host,
                       viewmodel::BaseViewModel& view_model,
                       app::AssetManager& assets,
                       std::optional<lemmy::Community> community,
                       OnDone on_done);
    // Edit an existing post.
    static std::unique_ptr<PostComposerScreen> edit(Host& host,
                                                    viewmodel::BaseViewModel& view_model,
                                                    app::AssetManager& assets,
                                                    const lemmy::Post& post,
                                                    OnDone on_done);

    bool handle_key(uint32_t key) override;
    std::string title() const override;
    bool accepts_text() const override;
    std::string help_badge() const override { return "NEW POST"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    enum Row { kCommunity, kTitle, kLink, kImage, kBody, kNsfw, kSubmit, kRowCount };

    PostComposerScreen(Host& host,
                       viewmodel::BaseViewModel& view_model,
                       app::AssetManager& assets,
                       std::optional<lemmy::Community> community,
                       std::optional<lemmy::Post> editing,
                       OnDone on_done);

    void build_content(lv_obj_t* content) override;
    lv_obj_t* make_row(lv_obj_t* parent, const char* caption);
    lv_obj_t* make_button(lv_obj_t* parent, const std::string& text, lv_obj_t** label);
    void focus(int row);
    void move_focus(int step);
    bool row_visible(int row) const;
    void update_rows();
    void activate();
    void pick_community();
    void pick_image();
    void submit();
    void create_or_update(const std::string& url);
    bool dirty() const;

    std::optional<lemmy::Community> community_;
    std::optional<lemmy::Post> editing_;
    bool community_fixed_{false};
    OnDone on_done_;

    lv_obj_t* scroller_{nullptr};
    std::vector<lv_obj_t*> rows_;   // container per Row
    lv_obj_t* community_label_{nullptr};
    lv_obj_t* image_button_{nullptr};
    lv_obj_t* image_label_{nullptr};
    lv_obj_t* thumb_{nullptr};
    lv_obj_t* nsfw_button_{nullptr};
    lv_obj_t* nsfw_label_{nullptr};
    lv_obj_t* submit_button_{nullptr};
    lv_obj_t* submit_label_{nullptr};
    lv_obj_t* community_button_{nullptr};
    std::unique_ptr<view::widgets::TextField> title_;
    std::unique_ptr<view::widgets::TextField> link_;
    std::unique_ptr<view::widgets::TextField> body_;
    view::widgets::PickerPopup picker_;

    std::string image_path_;
    bool nsfw_{false};
    int focused_{kTitle};
    bool busy_{false};
};

} // namespace screen
