/*
 * SPDX-License-Identifier: MIT
 *
 * JSON -> lemmy types for API v3 responses. Each function takes the raw
 * response body and throws std::exception on malformed input.
 */

#pragma once

#include "types.h"

#include <string>
#include <vector>

namespace lemmy::parse {

Site site(const std::string& body);
PostPage post_list(const std::string& body);
PostDetail post_detail(const std::string& body);
std::vector<Comment> comment_list(const std::string& body);

// Lemmy errors look like {"error":"couldnt_find_post"}; returns "" if absent.
std::string error_code(const std::string& body);

} // namespace lemmy::parse
