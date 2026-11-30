/*
 * SPDX-License-Identifier: MIT
 *
 * Full-screen image viewer with three zoom levels, cycled with Enter:
 * full width (the default; tall images scroll up/down), full size (the
 * image's own pixels, up to 2048 px, panned in all four directions) and fit
 * (the whole image on screen).
 */

#pragma once

#include "base_screen.h"
#include "types.h"

#include <memory>

#include <string>
#include <vector>

namespace screen {

// Image candidates for a post, best first, sized for `size` pixels where the
// server can resize. Link posts without a direct image still have Lemmy's
// preview thumbnail. Empty if the post has no image.
std::vector<std::string> post_image_urls(const lemmy::Post& post, int size);

class ImageScreen : public BaseScreen {
public:
    // `urls` are tried in order until one loads.
    ImageScreen(Host& host,
                viewmodel::BaseViewModel& view_model,
                app::AssetManager& assets,
                std::string caption,
                std::vector<std::string> urls);

    // Viewer for a post's image; nullptr if the post has none.
    static std::unique_ptr<ImageScreen> for_post(Host& host,
                                                 viewmodel::BaseViewModel& view_model,
                                                 app::AssetManager& assets,
                                                 const lemmy::Post& post);

    std::string title() const override;
    std::string help_badge() const override { return "IMAGE"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;
    bool handle_key(uint32_t key) override;

private:
    void build_content(lv_obj_t* content) override;
    enum class Mode { FullWidth, FullSize, Fit };

    void show();
    void place(lv_obj_t* box);
    void scroll_by(int dx, int dy);

    std::string caption_;
    std::vector<std::string> urls_;
    Mode mode_{Mode::FullWidth};
    lv_obj_t* scroller_{nullptr};
};

} // namespace screen
