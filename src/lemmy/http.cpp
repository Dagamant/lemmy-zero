/*
 * SPDX-License-Identifier: MIT
 */

#include "http.h"

#include <curl/curl.h>

#include <mutex>

#ifndef LEMMY_ZERO_VERSION
#define LEMMY_ZERO_VERSION "dev"
#endif

namespace lemmy::http {
namespace {

constexpr long kConnectTimeoutSeconds = 10;
constexpr long kTimeoutSeconds = 20;

struct Sink {
    std::string* body;
    size_t max_bytes;
};

size_t write_cb(char* data, size_t size, size_t count, void* user) {
    auto* sink = static_cast<Sink*>(user);
    const auto bytes = size * count;
    if (sink->body->size() + bytes > sink->max_bytes) return 0;  // aborts the transfer
    sink->body->append(data, bytes);
    return bytes;
}

int progress_cb(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    const auto* cancel = static_cast<const std::atomic<bool>*>(user);
    return cancel && cancel->load() ? 1 : 0;  // non-zero aborts
}

std::string friendly_transport_error(CURLcode code) {
    switch (code) {
        case CURLE_COULDNT_RESOLVE_HOST:
            return "Can't find that server";
        case CURLE_COULDNT_CONNECT:
            return "Couldn't connect to the server";
        case CURLE_OPERATION_TIMEDOUT:
            return "The server took too long to answer";
        case CURLE_SSL_CONNECT_ERROR:
        case CURLE_PEER_FAILED_VERIFICATION:
        case CURLE_SSL_CACERT_BADFILE:
            return "Secure connection failed";
        case CURLE_WRITE_ERROR:
            return "Response too large";
        case CURLE_GOT_NOTHING:
        case CURLE_RECV_ERROR:
        case CURLE_SEND_ERROR:
            return "Connection dropped";
        default:
            return "Network error";
    }
}

} // namespace

void global_init() {
    static std::once_flag once;
    std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
}

Response get(const std::string& url, const char* accept, size_t max_bytes,
             const std::atomic<bool>* cancel) {
    Request request;
    request.url = url;
    request.accept = accept;
    request.max_bytes = max_bytes;
    request.cancel = cancel;
    return perform(request);
}

Response perform(const Request& request) {
    const auto& url = request.url;
    const auto* cancel = request.cancel;
    global_init();
    Response response;
    CURL* curl = curl_easy_init();
    if (!curl) {
        response.transport_error = "Couldn't start a request";
        return response;
    }
    char error_buffer[CURL_ERROR_SIZE] = {};
    const std::string accept_header = "Accept: " + request.accept;
    curl_slist* headers = curl_slist_append(nullptr, accept_header.c_str());
    if (!request.bearer_token.empty()) {
        const std::string auth = "Authorization: Bearer " + request.bearer_token;
        headers = curl_slist_append(headers, auth.c_str());
    }
    if (request.method != Method::Get && !request.file) {
        headers = curl_slist_append(headers, "Content-Type: application/json");
    }
    if (!request.cookie.empty()) {
        const std::string cookie = "Cookie: " + request.cookie;
        headers = curl_slist_append(headers, cookie.c_str());
    }
    Sink sink{&response.body, request.max_bytes};

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    if (request.method == Method::Post) {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
    } else if (request.method == Method::Put) {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "PUT");
    }
    curl_mime* mime = nullptr;
    if (request.file) {
        mime = curl_mime_init(curl);
        curl_mimepart* part = curl_mime_addpart(mime);
        curl_mime_name(part, request.file->field.c_str());
        curl_mime_filename(part, request.file->filename.c_str());
        curl_mime_type(part, request.file->content_type.c_str());
        curl_mime_data(part, request.file->data.data(), request.file->data.size());
        curl_easy_setopt(curl, CURLOPT_MIMEPOST, mime);
    } else if (request.method != Method::Get) {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request.json_body.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(request.json_body.size()));
    }
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    const std::string user_agent =
        request.user_agent.empty() ? std::string("LemmyZero/" LEMMY_ZERO_VERSION) : request.user_agent;
    curl_easy_setopt(curl, CURLOPT_USERAGENT, user_agent.c_str());
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, kConnectTimeoutSeconds);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, request.timeout_seconds > 0 ? request.timeout_seconds : kTimeoutSeconds);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error_buffer);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);
    if (cancel) {
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progress_cb);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, cancel);
    }

    const CURLcode code = curl_easy_perform(curl);
    if (code != CURLE_OK) {
        response.transport_error = friendly_transport_error(code);
        response.transport_detail = error_buffer[0] ? error_buffer : curl_easy_strerror(code);
    }
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.status);
    char* content_type = nullptr;
    curl_easy_getinfo(curl, CURLINFO_CONTENT_TYPE, &content_type);
    if (content_type) response.content_type = content_type;
    char* effective_url = nullptr;
    curl_easy_getinfo(curl, CURLINFO_EFFECTIVE_URL, &effective_url);
    response.effective_url = effective_url ? effective_url : url;

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    if (mime) curl_mime_free(mime);
    return response;
}

std::string url_encode(const std::string& value) {
    CURL* curl = curl_easy_init();
    if (!curl) return value;
    char* escaped = curl_easy_escape(curl, value.c_str(), static_cast<int>(value.size()));
    std::string out = escaped ? escaped : value;
    curl_free(escaped);
    curl_easy_cleanup(curl);
    return out;
}

} // namespace lemmy::http
