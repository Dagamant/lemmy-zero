/*
 * SPDX-License-Identifier: MIT
 */

#include "article_loader.h"

#include "http.h"
#include "image.h"
#include "text.h"

#include <algorithm>
#include <cctype>

namespace lemmy {
namespace {

constexpr size_t kMaxPageBytes = 4 * 1024 * 1024;
constexpr long kPageTimeoutSeconds = 25;
// Many sites refuse unknown clients; present as a common mobile browser.
constexpr const char* kUserAgent =
    "Mozilla/5.0 (Linux; Android 14) AppleWebKit/537.36 (KHTML, like Gecko) "
    "Chrome/131.0 Mobile Safari/537.36 LemmyZero";

std::string mime_type(const std::string& content_type) {
    std::string value = content_type.substr(0, content_type.find(';'));
    value.erase(std::remove_if(value.begin(), value.end(), [](char c) { return std::isspace(static_cast<unsigned char>(c)); }),
                value.end());
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool looks_like_html(const std::string& body) {
    const std::string head = body.substr(0, 1024);
    std::string lowered(head.size(), ' ');
    std::transform(head.begin(), head.end(), lowered.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lowered.find("<html") != std::string::npos || lowered.find("<!doctype html") != std::string::npos ||
           lowered.find("<head") != std::string::npos || lowered.find("<body") != std::string::npos;
}

} // namespace

ArticleLoader::ArticleLoader(PostToUi post_to_ui) : post_to_ui_(std::move(post_to_ui)) {
    http::global_init();
    worker_ = std::thread([this] { run(); });
}

ArticleLoader::~ArticleLoader() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
        cancel_ = true;
        next_.reset();
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void ArticleLoader::load(const std::string& url, Callback callback) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        next_ = Job{url, std::move(callback), ++current_id_};
        cancel_ = true;  // stop the download in progress
    }
    cv_.notify_all();
}

void ArticleLoader::cancel() {
    std::lock_guard<std::mutex> lock(mutex_);
    next_.reset();
    ++current_id_;
    cancel_ = true;
}

WebPage ArticleLoader::parse(const std::string& url, const std::string& content_type,
                             const std::string& body) {
    WebPage page;
    page.url = url;
    page.content_type = mime_type(content_type);
    const auto& type = page.content_type;
    if (type.rfind("image/", 0) == 0 || (type.empty() && image::looks_like_image_url(url))) {
        page.is_image = true;
        return page;
    }
    const bool html = type == "text/html" || type == "application/xhtml+xml" ||
                      ((type.empty() || type == "application/octet-stream") && looks_like_html(body));
    if (html) {
        const std::string text = reader::to_utf8(body, reader::detect_charset(content_type, body));
        page.article = reader::extract(text, url);
        if (page.article.blocks.empty()) page.error = "No article text found on this page";
        return page;
    }
    if (type.rfind("text/", 0) == 0) {
        const std::string text = reader::to_utf8(body, reader::detect_charset(content_type, ""));
        page.article.title = text::url_domain(url);
        page.article.site_name = text::url_domain(url);
        // Paragraphs split on blank lines.
        size_t start = 0;
        while (start < text.size() && page.article.text_chars < 120000) {
            size_t end = text.find("\n\n", start);
            if (end == std::string::npos) end = text.size();
            std::string chunk = text.substr(start, end - start);
            while (!chunk.empty() && (chunk.back() == '\n' || chunk.back() == '\r')) chunk.pop_back();
            if (!chunk.empty()) {
                page.article.text_chars += chunk.size();
                page.article.blocks.push_back({reader::Block::Kind::Code, chunk, "", 0});
            }
            start = end + 2;
        }
        if (page.article.blocks.empty()) page.error = "The page is empty";
        return page;
    }
    if (type == "application/pdf") {
        page.error = "PDF files can't be shown in the reader";
    } else if (type.rfind("video/", 0) == 0 || type.rfind("audio/", 0) == 0) {
        page.error = "Videos and audio can't be played here";
    } else {
        page.error = "This link isn't a web page (" + (type.empty() ? std::string("unknown type") : type) + ")";
    }
    return page;
}

void ArticleLoader::run() {
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return stopping_ || next_.has_value(); });
            if (stopping_) return;
            job = std::move(*next_);
            next_.reset();
            cancel_ = false;
        }

        WebPage page;
        if (image::looks_like_image_url(job.url)) {
            // No need to download a picture just to find out it is one.
            page.url = job.url;
            page.is_image = true;
        } else {
            http::Request request;
            request.url = job.url;
            request.accept = "text/html,application/xhtml+xml,text/plain;q=0.9,*/*;q=0.5";
            request.user_agent = kUserAgent;
            request.max_bytes = kMaxPageBytes;
            request.timeout_seconds = kPageTimeoutSeconds;
            request.cancel = &cancel_;
            const auto response = http::perform(request);
            if (cancel_) continue;  // replaced or cancelled
            const std::string final_url = response.effective_url.empty() ? job.url : response.effective_url;
            if (!response.transport_error.empty()) {
                page.url = final_url;
                page.error = response.transport_error == "Response too large" ? "The page is too large"
                                                                                : response.transport_error;
            } else if (response.status < 200 || response.status >= 300) {
                page.url = final_url;
                page.error = response.status == 403 || response.status == 401
                                 ? "The site refused the request (HTTP " + std::to_string(response.status) + ")"
                             : response.status == 404 ? std::string("Page not found (HTTP 404)")
                                                      : "The site answered HTTP " + std::to_string(response.status);
            } else {
                page = parse(final_url, response.content_type, response.body);
            }
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopping_) return;
            if (job.id != current_id_) continue;  // a newer request replaced it
        }
        post_to_ui_([callback = std::move(job.callback), page = std::move(page)]() mutable {
            callback(std::move(page));
        });
    }
}

} // namespace lemmy
