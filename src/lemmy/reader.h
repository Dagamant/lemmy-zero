/*
 * SPDX-License-Identifier: MIT
 *
 * Reader view: turns a web page's HTML into its main article as plain text
 * blocks, without scripts, styles, menus, sidebars or comments (in the spirit
 * of Safari Reader / Mozilla Readability, much simplified).
 *
 * Pure functions, no network or LVGL, so they are unit tested on the host.
 */

#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace lemmy::reader {

struct Block {
    enum class Kind { Heading, Paragraph, ListItem, Quote, Code, Image, Caption };
    Kind kind{Kind::Paragraph};
    std::string text;  // plain UTF-8; for images the alt text
    std::string url;   // images: absolute source URL
    int level{0};      // headings: 1-6; list items: nesting depth (0 = top)
};

struct Link {
    std::string text;
    std::string url;   // absolute
};

struct Article {
    std::string title;
    std::string site_name;
    std::string byline;
    std::string published;   // as given by the page (ISO date when available)
    std::string excerpt;     // the page's description, if any
    std::vector<Block> blocks;
    std::vector<Link> links;   // links inside the article, in order, deduplicated
    size_t text_chars{0};      // characters of text in `blocks`
    bool truncated{false};     // stopped at the size limit
};

// Extracts the article from `html`. `page_url` (after redirects) is used to
// make links and image URLs absolute. Very long articles are cut at
// `max_chars` characters of text (`truncated` is set).
Article extract(const std::string& html, const std::string& page_url, size_t max_chars = 120000);

// Resolves `href` against `base` ("../a", "/a", "//host/a", "?q", "#x").
// Returns "" for javascript:, data: and other non-web links.
std::string resolve_url(const std::string& base, const std::string& href);

// Decodes HTML entities (named, &#123; and &#x7b;) to UTF-8.
std::string decode_entities(const std::string& text);

// Converts ISO-8859-1 / Windows-1252 text to UTF-8, and replaces invalid
// UTF-8 sequences in other text with U+FFFD. `charset` comes from the
// Content-Type header or <meta charset>; when empty, the page is checked.
std::string to_utf8(const std::string& body, const std::string& charset);

// The charset named in a Content-Type value or a page's <meta> tags.
std::string detect_charset(const std::string& content_type, const std::string& body);

// Web links in Lemmy markdown: [label](url), <url> and bare http(s) URLs,
// in order and deduplicated. Image embeds (![alt](url)) are left out.
std::vector<Link> markdown_links(const std::string& markdown);

} // namespace lemmy::reader
