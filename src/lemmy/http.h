/*
 * SPDX-License-Identifier: MIT
 *
 * Minimal blocking HTTP GET on libcurl, used from worker threads only.
 */

#pragma once

#include <cstddef>
#include <atomic>
#include <optional>
#include <string>

namespace lemmy::http {

struct Response {
    long status{};
    std::string body;
    std::string content_type;
    std::string effective_url;     // after redirects
    std::string transport_error;   // short, for the UI; empty on success
    std::string transport_detail;  // curl's message, for logs
};

// Call once before using get() from any thread (idempotent).
void global_init();

enum class Method { Get, Post, Put };

// A file sent as multipart/form-data (POST only).
struct FilePart {
    std::string field;         // form field name, e.g. "images[]"
    std::string filename;
    std::string content_type;  // e.g. "image/jpeg"
    std::string data;
};

struct Request {
    Method method = Method::Get;
    std::string url;
    std::string accept = "application/json";
    std::string json_body;     // sent as application/json for POST/PUT
    std::string bearer_token;  // "Authorization: Bearer ..." when not empty
    std::string cookie;        // "Cookie: ..." when not empty
    std::string user_agent;    // default "LemmyZero/<version>"
    std::optional<FilePart> file;  // replaces json_body when set
    long timeout_seconds = 20;
    size_t max_bytes = 8 * 1024 * 1024;
    const std::atomic<bool>* cancel = nullptr;  // stops the transfer when true
};

Response perform(const Request& request);

// If `cancel` becomes true, the transfer stops soon after.
Response get(const std::string& url, const char* accept, size_t max_bytes = 8 * 1024 * 1024,
             const std::atomic<bool>* cancel = nullptr);

std::string url_encode(const std::string& value);

} // namespace lemmy::http
