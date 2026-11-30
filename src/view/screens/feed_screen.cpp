/*
 * SPDX-License-Identifier: MIT
 */

#include "feed_screen.h"

#include "image_screen.h"
#include "instance_screen.h"
#include "post_screen.h"
#include "styles.h"
#include "text.h"
#include "image.h"
#include "image_box.h"

#include <algorithm>

namespace screen {
namespace {

constexpr int kPageSize = 20;
constexpr int kLoadMoreThreshold = 4;
constexpr int kThumbSize = 40;
// Thumbnails are requested a little larger than shown, which lets pict-rs
// share them across screens and keeps the downscale sharp.
constexpr int kThumbRequest = 96;

// Thumbnail candidates, best first: Lemmy's own thumbnail, then the link
// itself when it points straight at an image.
std::vector<std::string> preview_urls(const lemmy::Post& post) {
    std::vector<std::string> urls;
    if (!post.thumbnail_url.empty()) urls.push_back(lemmy::image::sized_url(post.thumbnail_url, kThumbRequest));
    if (lemmy::image::looks_like_image_url(post.url)) urls.push_back(lemmy::image::sized_url(post.url, kThumbRequest));
    return urls;
}

const lemmy::ListingType kFeedChoices[] = {lemmy::ListingType::Local, lemmy::ListingType::All};

std::string post_meta(const lemmy::Post& post, bool show_community) {
    std::string meta;
    auto add = [&meta](const std::string& part) {
        if (part.empty()) return;
        if (!meta.empty()) meta += " · ";
        meta += part;
    };
    if (post.featured) add("Pinned");
    if (post.nsfw) add("NSFW");
    if (post.locked) add("Locked");
    if (show_community) add(post.community.handle());
    else add(post.creator.handle());
    add("▲" + lemmy::text::compact_number(post.score));
    add(lemmy::text::compact_number(post.comments) + (post.comments == 1 ? " comment" : " comments"));
    add(lemmy::text::format_age(post.published));
    if (!post.url.empty()) add(lemmy::text::url_domain(post.url));
    return meta;
}

} // namespace

FeedScreen::FeedScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(host, view_model, assets), sort_(view_model.settings().post_sort) {
    init();
}

FeedScreen::FeedScreen(Host& host,
                       viewmodel::BaseViewModel& view_model,
                       app::AssetManager& assets,
                       lemmy::Community community)
    : BaseScreen(host, view_model, assets),
      community_(std::move(community)),
      sort_(view_model.settings().post_sort) {
    init();
}

std::string FeedScreen::title() const {
    const std::string sort = lemmy::label(sort_);
    if (community_) {
        return community_->handle() + " · " + sort;
    }
    auto* client = const_cast<FeedScreen*>(this)->host().client();
    const std::string host_name = client ? lemmy::instance_host(client->instance_url()) : "";
    return std::string(lemmy::to_string(const_cast<FeedScreen*>(this)->view_model().settings().listing)) +
           " · " + sort + (host_name.empty() ? "" : " · " + host_name);
}

std::vector<view::widgets::HelpRow> FeedScreen::help_rows() const {
    std::vector<view::widgets::HelpRow> rows = {
        {"f x / j k", "Up / down"},
        {"Space  b", "Page down / up"},
        {"Enter / c", "Open post"},
        {"o", "Sort"},
        {"p", "View post's image"},
    };
    if (community_) {
        rows.push_back({"Esc / z", "Back"});
    } else {
        rows.push_back({"v", "Feed: Local / All"});
        rows.push_back({"h", "Open post's community"});
        rows.push_back({"i", "Switch instance"});
    }
    rows.push_back({"g  t", "Top + refresh, light / dark"});
    return rows;
}

void FeedScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectableList>(content);
    list_->set_on_selection_changed([this](int) { maybe_load_more(); });
    if (community_) {
        set_footer("f/x move  c open  o sort  g refresh  z back  ? keys");
    } else {
        set_footer("f/x move  c open  v feed  o sort  h community  ? keys");
    }
    reload();
}

void FeedScreen::reload() {
    ++generation_;
    picker_.close();
    list_->clear();
    loading_item_ = nullptr;
    posts_.clear();
    next_page_.clear();
    end_reached_ = false;
    loading_ = false;
    refresh_title();
    set_status("Loading...");
    load_more();
}

void FeedScreen::load_more() {
    auto* client = host().client();
    if (!client || loading_ || end_reached_) return;
    loading_ = true;
    const bool first_page = posts_.empty();

    if (!first_page) {
        auto& styles = view::Styles::get();
        loading_item_ = list_->add_item();
        auto* label = lv_label_create(loading_item_);
        lv_label_set_text(label, "Loading more...");
        lv_obj_add_style(label, styles.muted(), 0);
        lv_obj_set_style_text_font(label, styles.fonts().meta, 0);
    }

    const auto generation = generation_;
    std::optional<int64_t> community_id;
    if (community_) community_id = community_->id;
    client->list_posts(view_model().settings().listing, sort_, community_id, next_page_, kPageSize,
                       guarded([this, generation, first_page](lemmy::Result<lemmy::PostPage> result) {
                           if (generation != generation_) return;
                           on_page(std::move(result), first_page);
                       }));
}

void FeedScreen::on_page(lemmy::Result<lemmy::PostPage> result, bool first_page) {
    loading_ = false;
    if (loading_item_) {
        const int index = static_cast<int>(list_->count()) - 1;
        if (index >= 0 && list_->item(static_cast<size_t>(index)) == loading_item_) {
            list_->remove(static_cast<size_t>(index));
        }
        loading_item_ = nullptr;
    }

    if (auto* error = std::get_if<lemmy::Error>(&result)) {
        if (first_page) {
            set_status("Couldn't load posts.\n" + error->message + "\nPress g to retry.", true);
        } else {
            host().toast("Couldn't load more: " + error->message, ToastKind::Error);
        }
        return;
    }

    auto& page = std::get<lemmy::PostPage>(result);
    next_page_ = page.next_page;
    end_reached_ = page.posts.empty() || next_page_.empty();

    // Lemmy can repeat a post across pages when scores change; skip those.
    for (auto& post : page.posts) {
        const bool seen = std::any_of(posts_.begin(), posts_.end(),
                                      [&post](const lemmy::Post& p) { return p.id == post.id; });
        if (seen) continue;
        append_post_item(post);
        posts_.push_back(std::move(post));
    }

    if (posts_.empty()) {
        set_status(community_ ? "No posts in this community yet." : "No posts here yet.");
        return;
    }
    set_status("");
    if (first_page) list_->select(0);
    if (end_reached_ && !first_page) host().toast("That's everything", ToastKind::Info);
}

void FeedScreen::append_post_item(const lemmy::Post& post) {
    auto& styles = view::Styles::get();
    auto* item = list_->add_item();
    lv_obj_t* text_column = item;

    const auto thumbnail_urls = preview_urls(post);
    if (!thumbnail_urls.empty()) {
        lv_obj_set_flex_flow(item, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(item, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(item, 5, 0);

        auto* thumb = view::widgets::image_box_create(item, kThumbSize, kThumbSize);
        if (post.nsfw) {
            view::widgets::image_box_set_message(thumb, "NSFW");
        } else {
            view::widgets::image_box_load(thumb, host().images(), thumbnail_urls,
                                          {lemmy::image::Fit::Cover, false, false});
        }

        text_column = lv_obj_create(item);
        lv_obj_remove_style_all(text_column);
        lv_obj_set_height(text_column, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(text_column, 1);
        lv_obj_set_flex_flow(text_column, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(text_column, 1, 0);
        lv_obj_clear_flag(text_column, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(text_column, LV_OBJ_FLAG_CLICKABLE);
    }

    auto* title = lv_label_create(text_column);
    lv_label_set_text(title, lemmy::text::single_line(lemmy::text::markdown_to_plain(post.name)).c_str());
    lv_obj_set_width(title, LV_PCT(100));
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(title, styles.fonts().item, 0);
    lv_obj_set_style_max_height(title, lv_font_get_line_height(styles.fonts().item) * 2 + 2, 0);
    lv_obj_add_style(title, post.read ? styles.muted() : styles.text(), 0);

    auto* meta = lv_label_create(text_column);
    lv_label_set_text(meta, post_meta(post, !community_).c_str());
    lv_obj_set_width(meta, LV_PCT(100));
    lv_label_set_long_mode(meta, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(meta, styles.fonts().meta, 0);
    lv_obj_add_style(meta, styles.muted(), 0);
    lv_obj_set_height(meta, lv_font_get_line_height(styles.fonts().meta));
}

void FeedScreen::maybe_load_more() {
    if (loading_ || end_reached_) return;
    if (list_->selected() >= static_cast<int>(posts_.size()) - kLoadMoreThreshold) load_more();
}

void FeedScreen::open_selected() {
    const int index = list_->selected();
    if (index < 0 || index >= static_cast<int>(posts_.size())) return;
    host().push(std::make_unique<PostScreen>(host(), view_model(), assets(), posts_[index]));
}

void FeedScreen::open_selected_image() {
    const int index = list_->selected();
    if (index < 0 || index >= static_cast<int>(posts_.size())) return;
    auto viewer = ImageScreen::for_post(host(), view_model(), assets(), posts_[static_cast<size_t>(index)]);
    if (viewer) {
        host().push(std::move(viewer));
    } else {
        host().toast("This post has no image", ToastKind::Info);
    }
}

void FeedScreen::open_selected_community() {
    const int index = list_->selected();
    if (index < 0 || index >= static_cast<int>(posts_.size())) return;
    host().push(std::make_unique<FeedScreen>(host(), view_model(), assets(),
                                             posts_[index].community));
}

void FeedScreen::pick_feed() {
    std::vector<std::string> options;
    int current = 0;
    for (size_t i = 0; i < std::size(kFeedChoices); ++i) {
        options.emplace_back(lemmy::to_string(kFeedChoices[i]));
        if (kFeedChoices[i] == view_model().settings().listing) current = static_cast<int>(i);
    }
    picker_.open("Feed", options, current, [this](int choice) {
        view_model().settings().listing = kFeedChoices[choice];
        host().save_settings();
        reload();
    });
}

void FeedScreen::pick_sort() {
    std::vector<std::string> options;
    int current = 0;
    const auto& sorts = lemmy::post_sorts();
    for (size_t i = 0; i < sorts.size(); ++i) {
        options.emplace_back(lemmy::label(sorts[i]));
        if (sorts[i] == sort_) current = static_cast<int>(i);
    }
    picker_.open("Sort posts", options, current, [this](int choice) {
        sort_ = lemmy::post_sorts()[static_cast<size_t>(choice)];
        if (!community_) {
            view_model().settings().post_sort = sort_;
            host().save_settings();
        }
        reload();
    });
}

bool FeedScreen::handle_key(uint32_t key) {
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
        case ' ':
        case LV_KEY_NEXT:
            list_->page(1);
            maybe_load_more();
            return true;
        case 'b':
        case LV_KEY_PREV:
            list_->page(-1);
            return true;
        case LV_KEY_ENTER:
        case LV_KEY_RIGHT:
            open_selected();
            return true;
        case 'o':
            pick_sort();
            return true;
        case 'p':
            open_selected_image();
            return true;
        case 'g':
        case LV_KEY_HOME:
            reload();
            return true;
        case LV_KEY_END:
            if (!posts_.empty()) list_->select(static_cast<int>(posts_.size()) - 1);
            return true;
        case 't':
            view_model().toggle_dark_mode();
            return true;
        default:
            break;
    }

    if (!community_) {
        switch (key) {
            case 'v':
                pick_feed();
                return true;
            case 'h':
                open_selected_community();
                return true;
            case 'i':
                host().push(std::make_unique<InstanceScreen>(host(), view_model(), assets()));
                return true;
            default:
                break;
        }
    }
    return false;
}

} // namespace screen
