/*
 * SPDX-License-Identifier: MIT
 *
 * A framed box that shows a remote image. It shows a placeholder while the
 * image loads and a short message if it can't be shown. The decoded bitmap
 * is owned by the box and released when the box is deleted, so a box can be
 * deleted at any time, even while its image is still downloading.
 */

#pragma once

#include "image_loader.h"
#include "lvgl.h"

#include <functional>
#include <string>
#include <vector>

namespace view::widgets {

struct ImageBoxOptions {
    lemmy::image::Fit fit = lemmy::image::Fit::Cover;
    // Once loaded, set the box to the image's size (Contain and Width).
    bool shrink_to_image = false;
    // Shown when the image can't be loaded ("" keeps the empty frame).
    bool show_errors = true;
    // Decode box; 0 uses the box's content size.
    int decode_width = 0;
    int decode_height = 0;
    // Called after the image is shown (and the box resized, if asked).
    std::function<void(lv_obj_t* box)> on_loaded;
};

// Creates the box with a fixed outer size.
lv_obj_t* image_box_create(lv_obj_t* parent, int width, int height);

// Loads the first URL; if it fails, tries the next one, and so on. The
// image is decoded to fit inside the box's content area.
void image_box_load(lv_obj_t* box,
                    lemmy::ImageLoader& loader,
                    std::vector<std::string> urls,
                    ImageBoxOptions options = {});

void image_box_set_message(lv_obj_t* box, const std::string& message);

// True once an image is showing.
bool image_box_loaded(lv_obj_t* box);

} // namespace view::widgets
