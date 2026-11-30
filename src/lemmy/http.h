/*
 * SPDX-License-Identifier: MIT
 *
 * Minimal blocking HTTP GET on libcurl, used from worker threads only.
 */

#pragma once

#include <cstddef>
#include <atomic>
#include <string>

namespace lemmy::http {

struct Response {
    long status{};
    std::string body;
    std::string content_type;
    std::string transport_error;   // short, for the UI; empty on success
    std::string transport_detail;  // curl's message, for logs
};

// Call once before using get() from any thread (idempotent).
void global_init();

enum class Method { Get, Post, Put };

struct Request {
    Method method = Method::Get;
    std::string url;
    std::string accept = "application/json";
    std::string json_body;     // sent as application/json for POST/PUT
    std::string bearer_token;  // "Authorization: Bearer ..." when not empty
    size_t max_bytes = 8 * 1024 * 1024;
    const std::atomic<bool>* cancel = nullptr;  // stops the transfer when true
};

Response perform(const Request& request);

// If `cancel` becomes true, the transfer stops soon after.
Response get(const std::string& url, const char* accept, size_t max_bytes = 8 * 1024 * 1024,
             const std::atomic<bool>* cancel = nullptr);

std::string url_encode(const std::string& value);

} // namespace lemmy::http
