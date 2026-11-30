/*
 * SPDX-License-Identifier: MIT
 *
 * JPEG/PNG decoding and resizing to ARGB8888 (LVGL's native format on the
 * CardputerZero, LV_COLOR_DEPTH 32). No LVGL dependency.
 */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace lemmy::image {

struct Bitmap {
    int width{};
    int height{};
    std::vector<uint32_t> pixels;  // 0xAARRGGBB, row-major

    bool empty() const { return width <= 0 || height <= 0; }
    size_t bytes() const { return pixels.size() * sizeof(uint32_t); }
};

enum class Fit {
    Contain,  // whole image visible inside the box, aspect kept
    Cover,    // box filled, aspect kept, overflow cropped from the center
    Width,    // as wide as the box (small images enlarged up to 4x), aspect
              // kept, but no taller than the box
};

// Decodes JPEG or PNG (detected from the data, not the URL). Large JPEGs are
// decoded at a reduced scale when they are much bigger than the target box,
// which keeps memory low on the device. Returns an empty bitmap and sets
// `error` for unsupported or corrupt data.
Bitmap decode(const std::string& data, int max_width, int max_height, Fit fit, std::string& error);

// Box-filter resize to fit (Contain) or fill (Cover) the given box. Only
// Fit::Width enlarges.
Bitmap resize(const Bitmap& source, int box_width, int box_height, Fit fit);

// True if the URL looks like an image Lemmy can serve or we can decode.
bool looks_like_image_url(const std::string& url);

// For images hosted by pict-rs (Lemmy's image server), asks the server for a
// JPEG no larger than `max_size` pixels, which also converts WebP/AVIF/GIF.
// Other URLs are returned unchanged.
std::string sized_url(const std::string& url, int max_size);

} // namespace lemmy::image
