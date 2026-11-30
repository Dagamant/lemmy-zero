/*
 * SPDX-License-Identifier: MIT
 *
 * Downloads (or, for file:// URLs, reads) and decodes images on background
 * threads, with an in-memory
 * cache of decoded bitmaps. Results are delivered through `post_to_ui`, like
 * Client. The most recent request is served first, so the rows on screen
 * load before ones the user has already scrolled past.
 */

#pragma once

#include "client.h"
#include "image.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace lemmy {

class ImageLoader {
public:
    using BitmapPtr = std::shared_ptr<const image::Bitmap>;
    // On failure `bitmap` is null and `error` says why.
    using Callback = std::function<void(BitmapPtr bitmap, const std::string& error)>;

    ImageLoader(PostToUi post_to_ui, int threads = 2, size_t cache_bytes = 6 * 1024 * 1024);
    ~ImageLoader();

    ImageLoader(const ImageLoader&) = delete;
    ImageLoader& operator=(const ImageLoader&) = delete;

    void load(const std::string& url, int width, int height, image::Fit fit, Callback callback);

private:
    struct Job {
        std::string key;
        std::string url;
        int width;
        int height;
        image::Fit fit;
    };

    void run();
    void store(const std::string& key, BitmapPtr bitmap);

    PostToUi post_to_ui_;
    size_t cache_limit_;

    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Job> jobs_;
    // Callbacks waiting on each key, so duplicate requests share one download.
    std::unordered_map<std::string, std::vector<Callback>> waiting_;
    bool stopping_{false};
    std::atomic<bool> cancel_{false};
    std::vector<std::thread> workers_;

    // LRU cache of decoded bitmaps.
    std::list<std::pair<std::string, BitmapPtr>> lru_;
    std::unordered_map<std::string, std::list<std::pair<std::string, BitmapPtr>>::iterator> index_;
    size_t cache_bytes_{0};
};

} // namespace lemmy
