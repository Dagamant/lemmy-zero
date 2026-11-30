/*
 * SPDX-License-Identifier: MIT
 *
 * Text helpers for rendering Lemmy content on a small text-only screen.
 */

#pragma once

#include <cstdint>
#include <ctime>
#include <string>

namespace lemmy::text {

// Converts Lemmy markdown to readable plain text: drops emphasis markers,
// turns [label](url) into "label", images into "[image: alt]", quotes into
// "| ", headings into plain lines, bullets into "- ", decodes common HTML
// entities, and collapses runs of blank lines.
std::string markdown_to_plain(const std::string& markdown);

// "now", "5m", "3h", "2d", "6w", "1y". `now` is injectable for tests.
std::string format_age(const std::string& iso8601_utc, std::time_t now = std::time(nullptr));

// 999 -> "999", 1234 -> "1.2k", 25300 -> "25k", 1500000 -> "1.5M".
std::string compact_number(int64_t value);

// Replaces newlines and tabs with spaces and trims; for single-line labels.
std::string single_line(const std::string& value);

// Host of a URL, without "www.", for "link to example.com" hints.
std::string url_domain(const std::string& url);

} // namespace lemmy::text
