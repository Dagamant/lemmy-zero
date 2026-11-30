/*
 * SPDX-License-Identifier: MIT
 */

#include "text.h"

#include <cctype>
#include <cstdio>
#include <sstream>
#include <vector>

namespace lemmy::text {
namespace {

std::string trim(const std::string& value) {
    size_t start = 0;
    while (start < value.size() && std::isspace(static_cast<unsigned char>(value[start]))) ++start;
    size_t end = value.size();
    while (end > start && std::isspace(static_cast<unsigned char>(value[end - 1]))) --end;
    return value.substr(start, end - start);
}

bool starts_with(const std::string& value, const std::string& prefix) {
    return value.compare(0, prefix.size(), prefix) == 0;
}

std::string decode_entities(const std::string& in) {
    static const std::pair<const char*, const char*> kEntities[] = {
        {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""},
        {"&#39;", "'"}, {"&#x27;", "'"}, {"&apos;", "'"}, {"&nbsp;", " "},
    };
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size();) {
        bool matched = false;
        if (in[i] == '&') {
            for (const auto& [entity, replacement] : kEntities) {
                if (in.compare(i, std::char_traits<char>::length(entity), entity) == 0) {
                    out += replacement;
                    i += std::char_traits<char>::length(entity);
                    matched = true;
                    break;
                }
            }
        }
        if (!matched) out += in[i++];
    }
    return out;
}

// Inline markdown: links, images, emphasis, code spans, spoilers.
std::string strip_inline(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size();) {
        const char c = in[i];

        // ![alt](url) and [label](url)
        if ((c == '!' && i + 1 < in.size() && in[i + 1] == '[') || c == '[') {
            const bool image = c == '!';
            const size_t label_start = i + (image ? 2 : 1);
            const size_t label_end = in.find(']', label_start);
            if (label_end != std::string::npos && label_end + 1 < in.size() &&
                in[label_end + 1] == '(') {
                const size_t url_end = in.find(')', label_end + 2);
                if (url_end != std::string::npos) {
                    const auto label = in.substr(label_start, label_end - label_start);
                    if (image) {
                        out += label.empty() ? "[image]" : "[image: " + label + "]";
                    } else {
                        out += label.empty() ? in.substr(label_end + 2, url_end - label_end - 2)
                                             : strip_inline(label);
                    }
                    i = url_end + 1;
                    continue;
                }
            }
        }

        // Emphasis and strikethrough markers: **, __, ~~, *, _ (word-boundary only for _)
        if (c == '*' || c == '~') {
            ++i;
            continue;
        }
        if (c == '_') {
            const bool prev_word = i > 0 && std::isalnum(static_cast<unsigned char>(in[i - 1]));
            const bool next_word = i + 1 < in.size() &&
                                   std::isalnum(static_cast<unsigned char>(in[i + 1]));
            if (!(prev_word && next_word)) {
                ++i;
                continue;
            }
        }
        if (c == '`') {
            ++i;
            continue;
        }
        // Superscript/subscript markers used by Lemmy: ^text^ and ~text~
        if (c == '^') {
            ++i;
            continue;
        }
        out += c;
        ++i;
    }
    return out;
}

} // namespace

std::string markdown_to_plain(const std::string& markdown) {
    std::istringstream input(decode_entities(markdown));
    std::vector<std::string> lines;
    std::string line;
    bool in_code_block = false;
    bool in_spoiler = false;

    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto trimmed = trim(line);

        if (starts_with(trimmed, "```") || starts_with(trimmed, "~~~")) {
            in_code_block = !in_code_block;
            continue;
        }
        if (in_code_block) {
            lines.push_back("  " + line);
            continue;
        }
        // Lemmy spoilers: ::: spoiler Title ... :::
        if (starts_with(trimmed, ":::")) {
            if (!in_spoiler) {
                auto title = trim(trimmed.substr(3));
                if (starts_with(title, "spoiler")) title = trim(title.substr(7));
                lines.push_back("[spoiler" + (title.empty() ? "" : ": " + title) + "]");
                in_spoiler = true;
            } else {
                in_spoiler = false;
            }
            continue;
        }
        if (trimmed == "---" || trimmed == "***" || trimmed == "___") {
            lines.push_back("----");
            continue;
        }

        std::string prefix;
        std::string rest = trimmed;
        int quote_depth = 0;
        while (starts_with(rest, ">")) {
            ++quote_depth;
            rest = trim(rest.substr(1));
        }
        for (int i = 0; i < quote_depth; ++i) prefix += "| ";

        if (starts_with(rest, "#")) {
            size_t hashes = 0;
            while (hashes < rest.size() && rest[hashes] == '#') ++hashes;
            if (hashes < rest.size() && rest[hashes] == ' ') rest = trim(rest.substr(hashes));
        } else if (starts_with(rest, "* ") || starts_with(rest, "+ ")) {
            rest = "- " + rest.substr(2);
            // Keep the leading indentation of nested lists.
            const auto indent = line.find_first_not_of(' ');
            if (indent != std::string::npos && indent >= 2) prefix += std::string(indent / 2 * 2, ' ');
        } else if (starts_with(rest, "- ")) {
            const auto indent = line.find_first_not_of(' ');
            if (indent != std::string::npos && indent >= 2) prefix += std::string(indent / 2 * 2, ' ');
        }

        // A list marker "- " must survive emphasis stripping, so split it off.
        std::string marker;
        if (starts_with(rest, "- ")) {
            marker = "- ";
            rest = rest.substr(2);
        }
        lines.push_back(prefix + marker + strip_inline(rest));
    }

    // Collapse multiple blank lines and trim leading/trailing blanks.
    std::string out;
    bool previous_blank = true;
    for (const auto& l : lines) {
        const bool blank = trim(l).empty();
        if (blank && previous_blank) continue;
        if (!out.empty()) out += '\n';
        out += blank ? "" : l;
        previous_blank = blank;
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
    return out;
}

std::string format_age(const std::string& iso8601_utc, std::time_t now) {
    std::tm tm{};
    int year, month, day, hour, minute, second;
    if (std::sscanf(iso8601_utc.c_str(), "%d-%d-%dT%d:%d:%d",
                    &year, &month, &day, &hour, &minute, &second) != 6) {
        return "";
    }
    tm.tm_year = year - 1900;
    tm.tm_mon = month - 1;
    tm.tm_mday = day;
    tm.tm_hour = hour;
    tm.tm_min = minute;
    tm.tm_sec = second;
    const std::time_t then = timegm(&tm);
    const long long diff = static_cast<long long>(now) - static_cast<long long>(then);
    if (diff < 60) return "now";
    if (diff < 3600) return std::to_string(diff / 60) + "m";
    if (diff < 86400) return std::to_string(diff / 3600) + "h";
    if (diff < 86400LL * 7) return std::to_string(diff / 86400) + "d";
    if (diff < 86400LL * 365) return std::to_string(diff / (86400LL * 7)) + "w";
    return std::to_string(diff / (86400LL * 365)) + "y";
}

std::string compact_number(int64_t value) {
    const bool negative = value < 0;
    const auto magnitude = negative ? -value : value;
    char buffer[32];
    if (magnitude < 1000) {
        std::snprintf(buffer, sizeof(buffer), "%lld", static_cast<long long>(magnitude));
    } else if (magnitude < 10000) {
        std::snprintf(buffer, sizeof(buffer), "%.1fk", magnitude / 1000.0);
    } else if (magnitude < 1000000) {
        std::snprintf(buffer, sizeof(buffer), "%lldk", static_cast<long long>(magnitude / 1000));
    } else {
        std::snprintf(buffer, sizeof(buffer), "%.1fM", magnitude / 1000000.0);
    }
    return (negative ? "-" : "") + std::string(buffer);
}

std::string single_line(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    bool previous_space = false;
    for (char c : value) {
        const bool space = c == '\n' || c == '\r' || c == '\t' || c == ' ';
        if (space) {
            if (!previous_space && !out.empty()) out += ' ';
        } else {
            out += c;
        }
        previous_space = space;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

std::string url_domain(const std::string& url) {
    auto start = url.find("://");
    start = start == std::string::npos ? 0 : start + 3;
    auto end = url.find_first_of("/?#", start);
    auto host = url.substr(start, end == std::string::npos ? std::string::npos : end - start);
    if (starts_with(host, "www.")) host = host.substr(4);
    return host;
}

} // namespace lemmy::text
