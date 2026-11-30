/*
 * SPDX-License-Identifier: MIT
 */

#include "image_loader.h"

#include <fstream>
#include <sstream>

#include "http.h"

namespace lemmy {
namespace {

constexpr size_t kMaxQueuedJobs = 48;
constexpr size_t kMaxImageBytes = 12 * 1024 * 1024;

} // namespace

ImageLoader::ImageLoader(PostToUi post_to_ui, int threads, size_t cache_bytes)
    : post_to_ui_(std::move(post_to_ui)), cache_limit_(cache_bytes) {
    http::global_init();
    for (int i = 0; i < threads; ++i) {
        workers_.emplace_back([this] { run(); });
    }
}

ImageLoader::~ImageLoader() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
        cancel_ = true;
        jobs_.clear();
        waiting_.clear();
    }
    cv_.notify_all();
    for (auto& worker : workers_) {
        if (worker.joinable()) worker.join();
    }
}

void ImageLoader::load(const std::string& url, int width, int height, image::Fit fit,
                       Callback callback) {
    const std::string key = url + "#" + std::to_string(width) + "x" + std::to_string(height) +
                            (fit == image::Fit::Cover ? "c" : fit == image::Fit::Width ? "w" : "f");
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (auto it = index_.find(key); it != index_.end()) {
            lru_.splice(lru_.begin(), lru_, it->second);
            auto bitmap = it->second->second;
            // Deliver asynchronously too, so callers see one behavior.
            post_to_ui_([callback = std::move(callback), bitmap] { callback(bitmap, ""); });
            return;
        }
        auto& callbacks = waiting_[key];
        callbacks.push_back(std::move(callback));
        if (callbacks.size() > 1) return;  // already queued or downloading

        jobs_.push_front(Job{key, url, width, height, fit});
        while (jobs_.size() > kMaxQueuedJobs) {
            // Drop the oldest request; its callers get an error.
            auto dropped = std::move(jobs_.back());
            jobs_.pop_back();
            auto waiting = std::move(waiting_[dropped.key]);
            waiting_.erase(dropped.key);
            post_to_ui_([waiting = std::move(waiting)] {
                for (auto& cb : waiting) cb(nullptr, "skipped");
            });
        }
    }
    cv_.notify_one();
}

void ImageLoader::run() {
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return stopping_ || !jobs_.empty(); });
            if (stopping_) return;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }

        BitmapPtr bitmap;
        std::string error;
        http::Response response;
        if (job.url.rfind("file://", 0) == 0) {
            // Local files (the image picker's preview).
            std::ifstream in(job.url.substr(7), std::ios::binary);
            if (in) {
                std::ostringstream data;
                data << in.rdbuf();
                response.body = data.str();
                response.status = response.body.size() <= kMaxImageBytes ? 200 : 413;
            } else {
                response.transport_error = "Can't open file";
            }
        } else {
            response = http::get(job.url, "image/jpeg,image/png,image/*;q=0.8", kMaxImageBytes, &cancel_);
        }
        if (response.status == 413) {
            error = "Too large to preview";
        } else if (!response.transport_error.empty()) {
            error = response.transport_error;
        } else if (response.status < 200 || response.status >= 300) {
            error = "HTTP " + std::to_string(response.status);
        } else {
            auto decoded = image::decode(response.body, job.width, job.height, job.fit, error);
            if (!decoded.empty()) {
                bitmap = std::make_shared<const image::Bitmap>(std::move(decoded));
            }
        }

        std::vector<Callback> callbacks;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopping_) return;
            if (bitmap) store(job.key, bitmap);
            auto it = waiting_.find(job.key);
            if (it != waiting_.end()) {
                callbacks = std::move(it->second);
                waiting_.erase(it);
            }
        }
        if (!callbacks.empty()) {
            post_to_ui_([callbacks = std::move(callbacks), bitmap, error]() mutable {
                for (auto& cb : callbacks) cb(bitmap, error);
            });
        }
    }
}

void ImageLoader::store(const std::string& key, BitmapPtr bitmap) {
    // Caller holds mutex_.
    if (bitmap->bytes() > cache_limit_) return;
    lru_.emplace_front(key, bitmap);
    index_[key] = lru_.begin();
    cache_bytes_ += bitmap->bytes();
    while (cache_bytes_ > cache_limit_ && !lru_.empty()) {
        auto& last = lru_.back();
        cache_bytes_ -= last.second->bytes();
        index_.erase(last.first);
        lru_.pop_back();
    }
}

} // namespace lemmy
