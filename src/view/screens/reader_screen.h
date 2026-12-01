/*
 * SPDX-License-Identifier: MIT
 *
 * Reader view for a web link: downloads the page and shows only its article
 * (title, byline, text, lists, quotes, code and pictures), without the
 * site's menus, ads, scripts or comments.
 */

#pragma once

#include "base_screen.h"
#include "picker_popup.h"
#include "reader.h"

#include <string>
#include <vector>

namespace screen {

class ReaderScreen : public BaseScreen {
public:
    ReaderScreen(Host& host,
                 viewmodel::BaseViewModel& view_model,
                 app::AssetManager& assets,
                 std::string url);
    ~ReaderScreen() override;

    std::string title() const override;
    std::string help_badge() const override { return "READER"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;
    bool handle_key(uint32_t key) override;

private:
    struct InlineImage {
        lv_obj_t* box;
        std::string url;
        bool requested;
    };

    void build_content(lv_obj_t* content) override;
    void load();
    void show_article();
    void render_more(size_t count);
    void add_block(const lemmy::reader::Block& block);
    void add_trailer();
    void scroll_by(int dy);
    void after_scroll();
    void load_visible_images();
    void open_links();
    void open_images();

    std::string url_;
    lemmy::reader::Article article_;
    size_t rendered_{0};
    bool loaded_{false};
    bool trailer_shown_{false};
    bool failed_{false};
    lv_obj_t* scroller_{nullptr};
    lv_obj_t* column_{nullptr};
    std::vector<InlineImage> images_;
    view::widgets::PickerPopup picker_;
};

// Links in a post or comment, for the "open link" picker. The post's own
// link comes first.
std::vector<lemmy::reader::Link> post_links(const std::string& post_url, const std::string& markdown);

// Opens `links` in the reader: directly when there is one, otherwise through
// `picker`. Shows a toast when there are none.
void open_reader_for(Host& host,
                     viewmodel::BaseViewModel& view_model,
                     app::AssetManager& assets,
                     view::widgets::PickerPopup& picker,
                     std::vector<lemmy::reader::Link> links);

} // namespace screen
