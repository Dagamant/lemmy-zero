/*
 * SPDX-License-Identifier: MIT
 */

#include "image_box.h"

#include "styles.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "src/misc/cache/instance/lv_image_header_cache.h"

#include <memory>

namespace view::widgets {
namespace {

struct Holder {
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
    lemmy::ImageLoader::BitmapPtr bitmap;
    lv_image_dsc_t dsc{};
    lv_obj_t* image{nullptr};
    lv_obj_t* label{nullptr};
};

Holder* holder_of(lv_obj_t* box) {
    return static_cast<Holder*>(lv_obj_get_user_data(box));
}

void release_image(Holder* holder) {
    if (holder->bitmap) {
        // The descriptor's address may be reused by the next image.
        lv_image_cache_drop(&holder->dsc);
        lv_image_header_cache_drop(&holder->dsc);
        holder->bitmap.reset();
    }
}

void on_delete(lv_event_t* event) {
    auto* box = static_cast<lv_obj_t*>(lv_event_get_target(event));
    auto* holder = holder_of(box);
    if (!holder) return;
    lv_obj_set_user_data(box, nullptr);
    // The image child is deleted with the box; just drop the pixels.
    release_image(holder);
    delete holder;
}

void show_bitmap(lv_obj_t* box, Holder* holder, lemmy::ImageLoader::BitmapPtr bitmap,
                 const ImageBoxOptions& options) {
    if (holder->label) {
        lv_obj_delete(holder->label);
        holder->label = nullptr;
    }
    if (!holder->image) {
        holder->image = lv_image_create(box);
        lv_obj_center(holder->image);
    }
    // Point the widget away before replacing the pixels it may be using.
    if (holder->bitmap) {
        lv_image_set_src(holder->image, nullptr);
        release_image(holder);
    }

    holder->bitmap = std::move(bitmap);
    auto& dsc = holder->dsc;
    dsc = lv_image_dsc_t{};
    dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
    dsc.header.w = static_cast<uint32_t>(holder->bitmap->width);
    dsc.header.h = static_cast<uint32_t>(holder->bitmap->height);
    dsc.header.stride = static_cast<uint32_t>(holder->bitmap->width * 4);
    dsc.data_size = static_cast<uint32_t>(holder->bitmap->bytes());
    dsc.data = reinterpret_cast<const uint8_t*>(holder->bitmap->pixels.data());
    lv_image_set_src(holder->image, &dsc);

    if (options.fit != lemmy::image::Fit::Cover && options.shrink_to_image) {
        const int border = lv_obj_get_style_border_width(box, LV_PART_MAIN);
        lv_obj_set_size(box, holder->bitmap->width + border * 2,
                        holder->bitmap->height + border * 2);
    }
}

void load_next(lv_obj_t* box, lemmy::ImageLoader& loader, std::shared_ptr<std::vector<std::string>> urls,
               size_t index, ImageBoxOptions options) {
    auto* holder = holder_of(box);
    if (!holder) return;
    if (index >= urls->size()) return;

    lv_obj_update_layout(box);
    const int width = options.decode_width > 0 ? options.decode_width : lv_obj_get_content_width(box);
    const int height = options.decode_height > 0 ? options.decode_height : lv_obj_get_content_height(box);
    std::weak_ptr<bool> alive = holder->alive;
    loader.load((*urls)[index], width, height, options.fit,
                [box, alive, &loader, urls, index, options](lemmy::ImageLoader::BitmapPtr bitmap,
                                                            const std::string& error) {
                    if (alive.expired()) return;
                    auto* holder = holder_of(box);
                    if (!holder) return;
                    if (bitmap && !bitmap->empty()) {
                        show_bitmap(box, holder, std::move(bitmap), options);
                        if (options.on_loaded) options.on_loaded(box);
                        return;
                    }
                    if (index + 1 < urls->size()) {
                        load_next(box, loader, urls, index + 1, options);
                        return;
                    }
                    if (options.show_errors && error != "skipped") image_box_set_message(box, error);
                });
}

} // namespace

lv_obj_t* image_box_create(lv_obj_t* parent, int width, int height) {
    auto* box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_add_style(box, Styles::get().image_box(), 0);
    lv_obj_set_size(box, width, height);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(box, new Holder());
    lv_obj_add_event_cb(box, on_delete, LV_EVENT_DELETE, nullptr);
    return box;
}

void image_box_load(lv_obj_t* box,
                    lemmy::ImageLoader& loader,
                    std::vector<std::string> urls,
                    ImageBoxOptions options) {
    std::vector<std::string> unique;
    for (auto& url : urls) {
        if (url.empty()) continue;
        bool seen = false;
        for (const auto& u : unique) seen = seen || u == url;
        if (!seen) unique.push_back(std::move(url));
    }
    if (unique.empty()) return;
    load_next(box, loader, std::make_shared<std::vector<std::string>>(std::move(unique)), 0, options);
}

void image_box_set_message(lv_obj_t* box, const std::string& message) {
    auto* holder = holder_of(box);
    if (!holder || message.empty()) return;
    if (!holder->label) {
        holder->label = lv_label_create(box);
        lv_obj_set_width(holder->label, LV_PCT(100));
        lv_obj_set_style_text_align(holder->label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(holder->label, Styles::get().fonts().meta, 0);
        lv_obj_center(holder->label);
    }
    lv_label_set_text(holder->label, message.c_str());
}

bool image_box_loaded(lv_obj_t* box) {
    auto* holder = holder_of(box);
    return holder && holder->bitmap;
}

} // namespace view::widgets
