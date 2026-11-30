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
LoginResponse login(const std::string& body);
// {post_view: ...} from vote/save calls.
Post post_response(const std::string& body);
// {comment_view: ...} from vote/save calls.
Comment comment_response(const std::string& body);
// {community_view: ...} from follow calls.
Community community_response(const std::string& body);
// {communities: [community_view, ...]}
std::vector<Community> community_list(const std::string& body);
// pict-rs upload response {"msg":"ok","files":[{"file","delete_token"}]}.
// Throws if the upload wasn't accepted.
UploadedImage upload(const std::string& body, const std::string& instance_url);

// Lemmy errors look like {"error":"couldnt_find_post"}; returns "" if absent.
std::string error_code(const std::string& body);

} // namespace lemmy::parse
