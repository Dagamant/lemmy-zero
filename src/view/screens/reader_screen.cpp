/*
 * SPDX-License-Identifier: MIT
 */

#include "reader_screen.h"

#include "article_loader.h"
#include "image_box.h"
#include "image_screen.h"
#include "styles.h"
#include "text.h"

#include <algorithm>
#include <memory>

namespace screen {
namespace {

using lemmy::reader::Block;

constexpr int kLineStep = 32;
constexpr size_t kFirstBatch = 30;
constexpr size_t kBatch = 20;
constexpr int kImagePlaceholderHeight = 40;
constexpr int kInlineImageMaxHeight = 200;
constexpr size_t kMaxPickerLabel = 70;

lv_obj_t* add_label(lv_obj_t* parent, const std::string& text, const lv_font_t* font, lv_style_t* style) {
    auto* label = lv_label_create(parent);
    lv_label_set_text(label, text.c_str());
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_add_style(label, style, 0);
    return label;
}

std::string shorten(std::string text, size_t max) {
    text = lemmy::text::single_line(text);
    if (text.size() <= max) return text;
    size_t cut = max;
    // Don't split a UTF-8 sequence.
    while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) --cut;
    return text.substr(0, cut) + "…";
}

std::string link_label(const lemmy::reader::Link& link) {
    const std::string domain = lemmy::text::url_domain(link.url);
    if (link.text == link.url || link.text.empty()) return shorten(link.url, kMaxPickerLabel);
    return shorten(link.text, kMaxPickerLabel - std::min<size_t>(domain.size(), 30)) + " · " + domain;
}

} // namespace

std::vector<lemmy::reader::Link> post_links(const std::string& post_url, const std::string& markdown) {
    std::vector<lemmy::reader::Link> links;
    if (!post_url.empty()) links.push_back({"Post link", post_url});
    for (auto& link : lemmy::reader::markdown_links(markdown)) {
        if (link.url == post_url) continue;
        links.push_back(std::move(link));
    }
    return links;
}

void open_reader_for(Host& host,
                     viewmodel::BaseViewModel& view_model,
                     app::AssetManager& assets,
                     view::widgets::PickerPopup& picker,
                     std::vector<lemmy::reader::Link> links) {
    if (links.empty()) {
        host.toast("No links here", ToastKind::Info);
        return;
    }
    if (links.size() == 1) {
        host.push(std::make_unique<ReaderScreen>(host, view_model, assets, links.front().url));
        return;
    }
    std::vector<std::string> options;
    options.reserve(links.size());
    for (const auto& link : links) options.push_back(link_label(link));
    picker.open("Open link", options, 0,
                [&host, &view_model, &assets, links = std::move(links)](int choice) {
                    host.push(std::make_unique<ReaderScreen>(host, view_model, assets,
                                                             links[static_cast<size_t>(choice)].url));
                });
}

ReaderScreen::ReaderScreen(Host& host,
                           viewmodel::BaseViewModel& view_model,
                           app::AssetManager& assets,
                           std::string url)
    : BaseScreen(host, view_model, assets), url_(std::move(url)) {
    init();
}

ReaderScreen::~ReaderScreen() {
    // Nothing else needs the page once this screen is gone.
    if (!loaded_ && !failed_) host().articles().cancel();
}

std::string ReaderScreen::title() const {
    return "Reader · " + lemmy::text::url_domain(url_);
}

std::vector<view::widgets::HelpRow> ReaderScreen::help_rows() const {
    return {
        {"f x  j k", "Scroll"},
        {"Space  b", "Page down / up"},
        {"Home  End", "Top / bottom"},
        {"l", "Links in the article"},
        {"p", "Pictures in the article"},
        {"g", "Reload"},
        {"t", "Light / dark"},
        {"Esc / z", "Back"},
    };
}

void ReaderScreen::build_content(lv_obj_t* content) {
    set_footer("f/x scroll  l links  p pictures  z back  ? keys");
    scroller_ = lv_obj_create(content);
    lv_obj_remove_style_all(scroller_);
    lv_obj_set_size(scroller_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollbar_mode(scroller_, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_scroll_dir(scroller_, LV_DIR_VER);
    lv_obj_clear_flag(scroller_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(scroller_, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_clear_flag(scroller_, LV_OBJ_FLAG_SCROLL_MOMENTUM);

    column_ = lv_obj_create(scroller_);
    lv_obj_remove_style_all(column_);
    lv_obj_set_width(column_, LV_PCT(100));
    lv_obj_set_height(column_, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(column_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_hor(column_, 6, 0);
    lv_obj_set_style_pad_ver(column_, 4, 0);
    lv_obj_set_style_pad_row(column_, 5, 0);
    load();
}

void ReaderScreen::load() {
    loaded_ = false;
    failed_ = false;
    rendered_ = 0;
    trailer_shown_ = false;
    images_.clear();
    lv_obj_clean(column_);
    lv_obj_scroll_to(scroller_, 0, 0, LV_ANIM_OFF);
    set_status("Loading " + lemmy::text::url_domain(url_) + "…");
    host().articles().load(url_, guarded([this](lemmy::WebPage page) {
        if (page.is_image) {
            // A picture link: show it in the image viewer instead.
            const std::string caption = lemmy::text::url_domain(page.url);
            host().pop();
            host().push(std::make_unique<ImageScreen>(host(), view_model(), assets(), caption,
                                                      std::vector<std::string>{page.url}));
            failed_ = true;
            return;
        }
        if (!page.url.empty()) url_ = page.url;
        refresh_title();
        if (!page.error.empty()) {
            failed_ = true;
            set_status(page.error + "\n\nEnter to try again · Esc to go back", true);
            return;
        }
        loaded_ = true;
        article_ = std::move(page.article);
        set_status("");
        show_article();
    }));
}

void ReaderScreen::show_article() {
    auto& styles = view::Styles::get();
    if (!article_.title.empty()) {
        add_label(column_, article_.title, styles.fonts().title, styles.text());
    }
    std::string meta = article_.site_name;
    if (!article_.byline.empty()) meta += (meta.empty() ? "" : " · ") + article_.byline;
    if (article_.published.size() >= 10) meta += (meta.empty() ? "" : " · ") + article_.published.substr(0, 10);
    const size_t minutes = std::max<size_t>(1, article_.text_chars / 1200);
    meta += (meta.empty() ? "" : " · ") + std::to_string(minutes) + " min read";
    add_label(column_, meta, styles.fonts().meta, styles.muted());
    render_more(kFirstBatch);
    lv_obj_update_layout(scroller_);
    load_visible_images();
}

void ReaderScreen::render_more(size_t count) {
    const size_t total = article_.blocks.size();
    const size_t end = std::min(total, rendered_ + count);
    for (; rendered_ < end; ++rendered_) add_block(article_.blocks[rendered_]);
    if (rendered_ == total && !trailer_shown_) {
        trailer_shown_ = true;
        add_trailer();
    }
}

void ReaderScreen::add_block(const Block& block) {
    auto& styles = view::Styles::get();
    const auto& fonts = styles.fonts();
    switch (block.kind) {
        case Block::Kind::Heading: {
            auto* label = add_label(column_, block.text, block.level <= 2 ? fonts.title : fonts.item, styles.text());
            lv_obj_set_style_pad_top(label, 4, 0);
            break;
        }
        case Block::Kind::Paragraph:
            add_label(column_, block.text, fonts.body, styles.text());
            break;
        case Block::Kind::ListItem: {
            auto* label = add_label(column_, block.text, fonts.body, styles.text());
            lv_obj_set_style_pad_left(label, 6 + 10 * std::min(block.level, 4), 0);
            break;
        }
        case Block::Kind::Quote: {
            auto* label = add_label(column_, block.text, fonts.body, styles.muted());
            lv_obj_set_style_border_side(label, LV_BORDER_SIDE_LEFT, 0);
            lv_obj_set_style_border_width(label, 2, 0);
            lv_obj_set_style_border_color(label, styles.colors().primary, 0);
            lv_obj_set_style_pad_left(label, 6, 0);
            break;
        }
        case Block::Kind::Code: {
            auto* label = add_label(column_, block.text, fonts.meta, styles.text());
            lv_obj_set_style_bg_color(label, lv_color_mix(styles.colors().text, styles.colors().surface, LV_OPA_10), 0);
            lv_obj_set_style_bg_opa(label, LV_OPA_COVER, 0);
            lv_obj_set_style_pad_all(label, 3, 0);
            break;
        }
        case Block::Kind::Caption:
            add_label(column_, block.text, fonts.meta, styles.muted());
            break;
        case Block::Kind::Image: {
            lv_obj_update_layout(column_);
            const int width = std::max(40, lv_obj_get_content_width(column_));
            auto* box = view::widgets::image_box_create(column_, width, kImagePlaceholderHeight);
            view::widgets::image_box_set_message(
                box, block.text.empty() ? "Picture" : "Picture: " + shorten(block.text, 60));
            images_.push_back({box, block.url, false});
            break;
        }
    }
}

void ReaderScreen::add_trailer() {
    auto& styles = view::Styles::get();
    std::string trailer;
    if (article_.truncated) trailer = "The article is too long; the rest was cut off.\n";
    trailer += url_;
    auto* label = add_label(column_, trailer, styles.fonts().meta, styles.muted());
    lv_obj_set_style_pad_top(label, 6, 0);
}

void ReaderScreen::scroll_by(int dy) {
    lv_obj_scroll_by_bounded(scroller_, 0, -dy, LV_ANIM_OFF);
    after_scroll();
}

void ReaderScreen::after_scroll() {
    // Render more blocks once the reader gets within two screens of the end.
    if (rendered_ < article_.blocks.size()) {
        const int view_h = lv_obj_get_content_height(scroller_);
        if (lv_obj_get_scroll_bottom(scroller_) < view_h * 2) {
            render_more(kBatch);
            lv_obj_update_layout(scroller_);
        }
    }
    load_visible_images();
}

void ReaderScreen::load_visible_images() {
    if (images_.empty()) return;
    const int view_h = lv_obj_get_content_height(scroller_);
    const int top = lv_obj_get_scroll_y(scroller_);
    for (auto& image : images_) {
        if (image.requested) continue;
        const int y = lv_obj_get_y(image.box) + lv_obj_get_y(column_);
        if (y > top + view_h * 2) break;  // the rest are further down
        if (y + lv_obj_get_height(image.box) < top - view_h) continue;
        image.requested = true;
        view::widgets::ImageBoxOptions options;
        options.fit = lemmy::image::Fit::Contain;
        options.shrink_to_image = true;
        options.decode_width = lv_obj_get_width(image.box) - 2;
        options.decode_height = kInlineImageMaxHeight;
        view::widgets::image_box_set_message(image.box, "Loading picture…");
        view::widgets::image_box_load(image.box, host().images(), {image.url}, options);
    }
}

void ReaderScreen::open_links() {
    if (!loaded_) return;
    if (article_.links.empty()) {
        host().toast("No links in this article", ToastKind::Info);
        return;
    }
    std::vector<lemmy::reader::Link> links = article_.links;
    // Always offer the picker here, even for one link, so a stray key press
    // doesn't leave the article.
    std::vector<std::string> options;
    options.reserve(links.size());
    for (const auto& link : links) options.push_back(link_label(link));
    const std::string title = "Links (" + std::to_string(links.size()) + ")";
    picker_.open(title, options, 0,
                 [this, links = std::move(links)](int choice) {
                     host().push(std::make_unique<ReaderScreen>(host(), view_model(), assets(),
                                                                links[static_cast<size_t>(choice)].url));
                 });
}

void ReaderScreen::open_images() {
    if (!loaded_) return;
    std::vector<const Block*> pictures;
    for (const auto& block : article_.blocks) {
        if (block.kind == Block::Kind::Image) pictures.push_back(&block);
    }
    if (pictures.empty()) {
        host().toast("No pictures in this article", ToastKind::Info);
        return;
    }
    const auto open = [this](const Block& block) {
        const std::string caption = block.text.empty() ? article_.title : block.text;
        host().push(std::make_unique<ImageScreen>(host(), view_model(), assets(),
                                                  lemmy::text::single_line(caption),
                                                  std::vector<std::string>{block.url}));
    };
    if (pictures.size() == 1) {
        open(*pictures.front());
        return;
    }
    std::vector<std::string> options;
    for (size_t i = 0; i < pictures.size(); ++i) {
        const auto& alt = pictures[i]->text;
        options.push_back(std::to_string(i + 1) + ". " + (alt.empty() ? std::string("Picture") : shorten(alt, 60)));
    }
    picker_.open("Pictures", options, 0, [pictures, open](int choice) {
        open(*pictures[static_cast<size_t>(choice)]);
    });
}

bool ReaderScreen::handle_key(uint32_t key) {
    if (picker_.is_open()) return picker_.handle_key(key);
    const int page = lv_obj_get_content_height(scroller_) - 24;
    switch (key) {
        case 'j':
        case LV_KEY_DOWN:
            scroll_by(kLineStep);
            return true;
        case 'k':
        case LV_KEY_UP:
            scroll_by(-kLineStep);
            return true;
        case ' ':
        case LV_KEY_NEXT:
            scroll_by(page);
            return true;
        case 'b':
        case LV_KEY_PREV:
            scroll_by(-page);
            return true;
        case LV_KEY_HOME:
            lv_obj_scroll_to_y(scroller_, 0, LV_ANIM_OFF);
            after_scroll();
            return true;
        case LV_KEY_END:
            render_more(article_.blocks.size());
            lv_obj_update_layout(scroller_);
            lv_obj_scroll_to_y(scroller_, LV_COORD_MAX, LV_ANIM_OFF);
            lv_obj_scroll_by_bounded(scroller_, 0, -lv_obj_get_scroll_bottom(scroller_), LV_ANIM_OFF);
            load_visible_images();
            return true;
        case LV_KEY_ENTER:
            if (failed_) load();
            return true;
        case 'g':
            load();
            return true;
        case 'l':
            open_links();
            return true;
        case 'p':
            open_images();
            return true;
        case 't':
            view_model().toggle_dark_mode();
            return true;
        default:
            return false;
    }
}

} // namespace screen
