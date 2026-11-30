/*
 * SPDX-License-Identifier: MIT
 */

#include "image.h"

#include <jpeglib.h>
#include <png.h>

#include <algorithm>
#include <cctype>
#include <csetjmp>
#include <cstring>

namespace lemmy::image {
namespace {

constexpr int kMaxSourceDimension = 8192;

bool is_jpeg(const std::string& data) {
    return data.size() > 3 && static_cast<uint8_t>(data[0]) == 0xFF &&
           static_cast<uint8_t>(data[1]) == 0xD8 && static_cast<uint8_t>(data[2]) == 0xFF;
}

bool is_png(const std::string& data) {
    static const uint8_t kSignature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    return data.size() > 8 && std::memcmp(data.data(), kSignature, 8) == 0;
}

std::string sniff(const std::string& data) {
    if (data.size() > 12 && data.compare(0, 4, "RIFF") == 0 && data.compare(8, 4, "WEBP") == 0) {
        return "WebP";
    }
    if (data.size() > 6 && data.compare(0, 3, "GIF") == 0) return "GIF";
    if (data.size() > 12 && data.compare(4, 4, "ftyp") == 0) return "AVIF/HEIC";
    if (!data.empty() && (data[0] == '<' || data[0] == '{')) return "a web page, not an image";
    return "unknown";
}

// ---- JPEG -----------------------------------------------------------------

struct JpegError {
    jpeg_error_mgr mgr;
    std::jmp_buf jump;
};

void jpeg_error_exit(j_common_ptr cinfo) {
    auto* error = reinterpret_cast<JpegError*>(cinfo->err);
    std::longjmp(error->jump, 1);
}

Bitmap decode_jpeg(const std::string& data, int max_width, int max_height, Fit fit,
                   std::string& error) {
    jpeg_decompress_struct cinfo{};
    JpegError jerr{};
    cinfo.err = jpeg_std_error(&jerr.mgr);
    jerr.mgr.error_exit = jpeg_error_exit;

    // Declared before setjmp: longjmp must not skip their destructors.
    Bitmap bitmap;
    std::vector<unsigned char> row;
    if (setjmp(jerr.jump)) {
        jpeg_destroy_decompress(&cinfo);
        error = "corrupt JPEG";
        return {};
    }

    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, reinterpret_cast<const unsigned char*>(data.data()),
                 static_cast<unsigned long>(data.size()));
    jpeg_read_header(&cinfo, TRUE);
    if (cinfo.image_width > kMaxSourceDimension || cinfo.image_height > kMaxSourceDimension) {
        jpeg_destroy_decompress(&cinfo);
        error = "image too large";
        return {};
    }

    // Let libjpeg scale down by 1/2, 1/4 or 1/8 while still staying at least
    // as large as the target box.
    const double sx = static_cast<double>(cinfo.image_width) / std::max(1, max_width);
    const double sy = static_cast<double>(cinfo.image_height) / std::max(1, max_height);
    const double factor = fit == Fit::Cover ? std::min(sx, sy) : std::max(sx, sy);
    unsigned denom = 1;
    while (denom < 8 && factor >= denom * 2) denom *= 2;
    cinfo.scale_num = 1;
    cinfo.scale_denom = denom;
    cinfo.out_color_space = JCS_RGB;

    jpeg_start_decompress(&cinfo);
    bitmap.width = static_cast<int>(cinfo.output_width);
    bitmap.height = static_cast<int>(cinfo.output_height);
    bitmap.pixels.resize(static_cast<size_t>(bitmap.width) * bitmap.height);
    row.resize(static_cast<size_t>(bitmap.width) * 3);
    while (cinfo.output_scanline < cinfo.output_height) {
        unsigned char* row_ptr = row.data();
        const int y = static_cast<int>(cinfo.output_scanline);
        jpeg_read_scanlines(&cinfo, &row_ptr, 1);
        uint32_t* out = &bitmap.pixels[static_cast<size_t>(y) * bitmap.width];
        for (int x = 0; x < bitmap.width; ++x) {
            out[x] = 0xFF000000u | (static_cast<uint32_t>(row[x * 3]) << 16) |
                     (static_cast<uint32_t>(row[x * 3 + 1]) << 8) | row[x * 3 + 2];
        }
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    return bitmap;
}

// ---- PNG ------------------------------------------------------------------

Bitmap decode_png(const std::string& data, std::string& error) {
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_memory(&image, data.data(), data.size())) {
        error = "corrupt PNG";
        return {};
    }
    if (image.width > kMaxSourceDimension || image.height > kMaxSourceDimension) {
        png_image_free(&image);
        error = "image too large";
        return {};
    }
    image.format = PNG_FORMAT_BGRA;  // little-endian 0xAARRGGBB
    Bitmap bitmap;
    bitmap.width = static_cast<int>(image.width);
    bitmap.height = static_cast<int>(image.height);
    bitmap.pixels.resize(static_cast<size_t>(bitmap.width) * bitmap.height);
    if (!png_image_finish_read(&image, nullptr, bitmap.pixels.data(), 0, nullptr)) {
        png_image_free(&image);
        error = "corrupt PNG";
        return {};
    }
    return bitmap;
}

} // namespace

constexpr double kMaxEnlarge = 4.0;

Bitmap resize(const Bitmap& src, int box_width, int box_height, Fit fit) {
    if (src.empty() || box_width <= 0 || box_height <= 0) return {};

    const double sx = static_cast<double>(box_width) / src.width;
    const double sy = static_cast<double>(box_height) / src.height;
    double scale = fit == Fit::Cover ? std::max(sx, sy) : std::min(sx, sy);
    // Only Width enlarges (nearest neighbour, via the same loop), up to 4x.
    scale = std::min(scale, fit == Fit::Width ? kMaxEnlarge : 1.0);

    // Source region to sample (Cover crops the center).
    int crop_w = src.width;
    int crop_h = src.height;
    int out_w = std::max(1, static_cast<int>(src.width * scale + 0.5));
    int out_h = std::max(1, static_cast<int>(src.height * scale + 0.5));
    if (fit == Fit::Cover) {
        out_w = std::min(out_w, box_width);
        out_h = std::min(out_h, box_height);
        crop_w = std::min(src.width, static_cast<int>(out_w / scale + 0.5));
        crop_h = std::min(src.height, static_cast<int>(out_h / scale + 0.5));
    }
    const int x0 = (src.width - crop_w) / 2;
    const int y0 = (src.height - crop_h) / 2;

    Bitmap out;
    out.width = out_w;
    out.height = out_h;
    out.pixels.resize(static_cast<size_t>(out_w) * out_h);

    for (int oy = 0; oy < out_h; ++oy) {
        const int sy0 = y0 + oy * crop_h / out_h;
        const int sy1 = std::max(sy0 + 1, y0 + (oy + 1) * crop_h / out_h);
        for (int ox = 0; ox < out_w; ++ox) {
            const int sx0 = x0 + ox * crop_w / out_w;
            const int sx1 = std::max(sx0 + 1, x0 + (ox + 1) * crop_w / out_w);
            uint32_t a = 0, r = 0, g = 0, b = 0, n = 0;
            for (int y = sy0; y < sy1; ++y) {
                const uint32_t* row = &src.pixels[static_cast<size_t>(y) * src.width];
                for (int x = sx0; x < sx1; ++x) {
                    const uint32_t p = row[x];
                    a += p >> 24;
                    r += (p >> 16) & 0xFF;
                    g += (p >> 8) & 0xFF;
                    b += p & 0xFF;
                    ++n;
                }
            }
            out.pixels[static_cast<size_t>(oy) * out_w + ox] =
                ((a / n) << 24) | ((r / n) << 16) | ((g / n) << 8) | (b / n);
        }
    }
    return out;
}

Bitmap decode(const std::string& data, int max_width, int max_height, Fit fit, std::string& error) {
    Bitmap decoded;
    if (is_jpeg(data)) {
        decoded = decode_jpeg(data, max_width, max_height, fit, error);
    } else if (is_png(data)) {
        decoded = decode_png(data, error);
    } else {
        error = "unsupported format (" + sniff(data) + ")";
        return {};
    }
    if (decoded.empty()) return {};
    if (decoded.width <= max_width && decoded.height <= max_height &&
        (fit != Fit::Width || decoded.width == max_width)) {
        return decoded;
    }
    return resize(decoded, max_width, max_height, fit);
}

bool looks_like_image_url(const std::string& url) {
    if (url.find("/pictrs/image/") != std::string::npos) return true;
    auto path_end = url.find_first_of("?#");
    std::string path = url.substr(0, path_end);
    std::transform(path.begin(), path.end(), path.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const char* ext : {".jpg", ".jpeg", ".png", ".webp", ".gif", ".avif"}) {
        const size_t len = std::strlen(ext);
        if (path.size() > len && path.compare(path.size() - len, len, ext) == 0) return true;
    }
    return false;
}

std::string sized_url(const std::string& url, int max_size) {
    if (url.find("/pictrs/image/") == std::string::npos) return url;
    const std::string base = url.substr(0, url.find('?'));
    return base + "?format=jpg&thumbnail=" + std::to_string(max_size);
}

} // namespace lemmy::image
