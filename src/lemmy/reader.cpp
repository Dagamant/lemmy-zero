/*
 * SPDX-License-Identifier: MIT
 */

#include "reader.h"

#include "text.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <memory>
#include <unordered_set>

namespace lemmy::reader {
namespace {

// ---------------------------------------------------------------------------
// Small string helpers

std::string lower(std::string value) {
    for (auto& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

std::string trim(const std::string& value) {
    size_t start = 0;
    while (start < value.size() && is_space(value[start])) ++start;
    size_t end = value.size();
    while (end > start && is_space(value[end - 1])) --end;
    return value.substr(start, end - start);
}

// Collapses all whitespace runs to single spaces and trims.
std::string collapse(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    bool space = false;
    for (char c : value) {
        if (is_space(c)) {
            space = true;
            continue;
        }
        if (space && !out.empty()) out += ' ';
        space = false;
        out += c;
    }
    return out;
}

bool contains_any(const std::string& haystack, const char* const* needles, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (haystack.find(needles[i]) != std::string::npos) return true;
    }
    return false;
}

void append_utf8(std::string& out, uint32_t cp) {
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// Windows-1252 0x80-0x9F; the rest of the byte range maps to Latin-1.
constexpr uint16_t kCp1252High[32] = {
    0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD,
    0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178,
};

// ---------------------------------------------------------------------------
// A tolerant HTML parser producing a small DOM.

struct Node {
    std::string tag;   // lower case; empty for text nodes
    std::string text;  // text nodes: raw (entities not yet decoded)
    std::vector<std::pair<std::string, std::string>> attrs;
    std::vector<Node*> children;
    Node* parent{nullptr};
    // Readability bookkeeping.
    size_t text_len{0};
    size_t link_len{0};
    double score{0};
    bool scored{false};
    bool removed{false};

    bool is_text() const { return tag.empty(); }
    const std::string* attr(const char* name) const {
        for (const auto& [key, value] : attrs) {
            if (key == name) return &value;
        }
        return nullptr;
    }
    std::string attr_or(const char* name) const {
        const auto* value = attr(name);
        return value ? *value : std::string();
    }
};

const std::unordered_set<std::string>& void_tags() {
    static const std::unordered_set<std::string> tags = {
        "area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta",
        "param", "source", "track", "wbr", "keygen", "frame",
    };
    return tags;
}

// Starting one of these closes an open <p>.
const std::unordered_set<std::string>& closes_p() {
    static const std::unordered_set<std::string> tags = {
        "address", "article", "aside", "blockquote", "details", "div", "dl", "fieldset",
        "figcaption", "figure", "footer", "form", "h1", "h2", "h3", "h4", "h5", "h6",
        "header", "hr", "main", "menu", "nav", "ol", "p", "pre", "section", "table", "ul",
    };
    return tags;
}

// Content of these is raw text up to the matching end tag.
bool is_raw_text(const std::string& tag) {
    return tag == "script" || tag == "style" || tag == "title" || tag == "textarea" ||
           tag == "noscript" || tag == "xmp" || tag == "template" || tag == "iframe" ||
           tag == "noembed" || tag == "noframes";
}

class Parser {
public:
    explicit Parser(const std::string& html) : html_(html) {
        root_ = make("#root");
        stack_.push_back(root_);
    }

    Node* root() const { return root_; }
    const std::string& title() const { return title_; }

    void run() {
        const size_t n = html_.size();
        size_t i = 0;
        while (i < n) {
            if (html_[i] != '<') {
                const size_t next = html_.find('<', i);
                add_text(html_.substr(i, (next == std::string::npos ? n : next) - i));
                i = next == std::string::npos ? n : next;
                continue;
            }
            if (html_.compare(i, 4, "<!--") == 0) {
                const size_t end = html_.find("-->", i + 4);
                i = end == std::string::npos ? n : end + 3;
                continue;
            }
            if (i + 1 < n && (html_[i + 1] == '!' || html_[i + 1] == '?')) {
                const size_t end = html_.find('>', i);
                i = end == std::string::npos ? n : end + 1;
                continue;
            }
            if (i + 1 < n && html_[i + 1] == '/') {
                size_t j = i + 2;
                const size_t start = j;
                while (j < n && (std::isalnum(static_cast<unsigned char>(html_[j])) || html_[j] == '-' ||
                                 html_[j] == ':')) {
                    ++j;
                }
                const std::string name = lower(html_.substr(start, j - start));
                const size_t end = html_.find('>', j);
                i = end == std::string::npos ? n : end + 1;
                if (!name.empty()) close(name);
                continue;
            }
            if (i + 1 < n && std::isalpha(static_cast<unsigned char>(html_[i + 1]))) {
                i = parse_start_tag(i);
                continue;
            }
            add_text("<");
            ++i;
        }
    }

private:
    Node* make(const std::string& tag) {
        nodes_.push_back(std::make_unique<Node>());
        nodes_.back()->tag = tag;
        return nodes_.back().get();
    }

    Node* current() const { return stack_.back(); }

    void append(Node* node) {
        node->parent = current();
        current()->children.push_back(node);
    }

    void add_text(const std::string& text) {
        if (text.empty()) return;
        auto* parent = current();
        if (!parent->children.empty() && parent->children.back()->is_text()) {
            parent->children.back()->text += text;
            return;
        }
        auto* node = make("");
        node->text = text;
        append(node);
    }

    bool in_stack(const std::string& tag, const std::unordered_set<std::string>& stop) const {
        for (auto it = stack_.rbegin(); it != stack_.rend(); ++it) {
            if ((*it)->tag == tag) return true;
            if (stop.count((*it)->tag)) return false;
        }
        return false;
    }

    void close(const std::string& tag) {
        for (size_t k = stack_.size(); k-- > 1;) {
            if (stack_[k]->tag == tag) {
                stack_.resize(k);
                return;
            }
        }
        // An unmatched end tag is ignored.
    }

    void implicit_close(const std::string& tag) {
        static const std::unordered_set<std::string> list_scope = {"ul", "ol", "menu", "table"};
        static const std::unordered_set<std::string> dl_scope = {"dl", "table"};
        static const std::unordered_set<std::string> table_scope = {"table"};
        if (closes_p().count(tag) && in_stack("p", {"button", "table", "td", "th", "li", "blockquote"})) {
            close("p");
        }
        if (tag == "li" && in_stack("li", list_scope)) close("li");
        if ((tag == "dt" || tag == "dd")) {
            if (in_stack("dt", dl_scope)) close("dt");
            if (in_stack("dd", dl_scope)) close("dd");
        }
        if (tag == "tr" || tag == "tbody" || tag == "thead" || tag == "tfoot") {
            if (in_stack("td", table_scope)) close("td");
            if (in_stack("th", table_scope)) close("th");
            if (tag == "tr" && in_stack("tr", table_scope)) close("tr");
        }
        if (tag == "td" || tag == "th") {
            if (in_stack("td", table_scope)) close("td");
            if (in_stack("th", table_scope)) close("th");
        }
        if (tag == "option" && current()->tag == "option") close("option");
    }

    size_t parse_start_tag(size_t i) {
        const size_t n = html_.size();
        size_t j = i + 1;
        const size_t start = j;
        while (j < n && (std::isalnum(static_cast<unsigned char>(html_[j])) || html_[j] == '-' ||
                         html_[j] == ':' || html_[j] == '_')) {
            ++j;
        }
        const std::string tag = lower(html_.substr(start, j - start));
        std::vector<std::pair<std::string, std::string>> attrs;
        bool self_closing = false;
        while (j < n && html_[j] != '>') {
            if (is_space(html_[j])) {
                ++j;
                continue;
            }
            if (html_[j] == '/') {
                self_closing = j + 1 < n && html_[j + 1] == '>';
                ++j;
                continue;
            }
            const size_t name_start = j;
            while (j < n && !is_space(html_[j]) && html_[j] != '=' && html_[j] != '>' &&
                   !(html_[j] == '/' && j + 1 < n && html_[j + 1] == '>')) {
                ++j;
            }
            std::string name = lower(html_.substr(name_start, j - name_start));
            while (j < n && is_space(html_[j])) ++j;
            std::string value;
            if (j < n && html_[j] == '=') {
                ++j;
                while (j < n && is_space(html_[j])) ++j;
                if (j < n && (html_[j] == '"' || html_[j] == '\'')) {
                    const char quote = html_[j];
                    const size_t end = html_.find(quote, j + 1);
                    const size_t stop = end == std::string::npos ? n : end;
                    value = html_.substr(j + 1, stop - j - 1);
                    j = end == std::string::npos ? n : end + 1;
                } else {
                    const size_t value_start = j;
                    while (j < n && !is_space(html_[j]) && html_[j] != '>') ++j;
                    value = html_.substr(value_start, j - value_start);
                }
            }
            if (!name.empty() && attrs.size() < 32) attrs.emplace_back(std::move(name), std::move(value));
        }
        size_t after = j < n ? j + 1 : n;

        implicit_close(tag);
        auto* node = make(tag);
        node->attrs = std::move(attrs);
        append(node);

        if (is_raw_text(tag) && !self_closing) {
            // Find the matching end tag, ignoring case.
            const std::string end_tag = "</" + tag;
            size_t k = after;
            size_t found = std::string::npos;
            while (k < n) {
                const size_t lt = html_.find("</", k);
                if (lt == std::string::npos) break;
                if (lower(html_.substr(lt, end_tag.size())) == end_tag) {
                    found = lt;
                    break;
                }
                k = lt + 2;
            }
            const size_t content_end = found == std::string::npos ? n : found;
            if (tag == "title" && title_.empty()) {
                title_ = html_.substr(after, content_end - after);
            }
            if (found == std::string::npos) return n;
            const size_t close_gt = html_.find('>', found);
            return close_gt == std::string::npos ? n : close_gt + 1;
        }
        if (!self_closing && !void_tags().count(tag)) stack_.push_back(node);
        return after;
    }

    const std::string& html_;
    std::vector<std::unique_ptr<Node>> nodes_;
    std::vector<Node*> stack_;
    Node* root_{nullptr};
    std::string title_;
};

// ---------------------------------------------------------------------------
// Readability-style scoring.

const char* const kUnlikely[] = {
    "-ad-", "ai2html", "banner", "breadcrumb", "combx", "comment", "community", "cover-wrap",
    "disqus", "extra", "footer", "gdpr", "header", "legends", "menu", "related", "remark",
    "replies", "rss", "shoutbox", "sidebar", "skyscraper", "social", "sponsor", "supplemental",
    "ad-break", "agegate", "pagination", "pager", "popup", "yom-remote", "cookie", "consent",
    "newsletter", "subscribe", "share", "sharing", "promo", "modal", "toolbar", "skip-link",
    "skiplink", "signup", "paywall", "outbrain", "taboola", "recommend",
};
const char* const kMaybe[] = {"and", "article", "body", "column", "content", "main", "shadow"};
const char* const kPositive[] = {
    "article", "body", "content", "entry", "hentry", "h-entry", "main", "page", "post", "text",
    "blog", "story", "prose",
};
const char* const kNegative[] = {
    "-ad-", "hidden", "banner", "combx", "comment", "com-", "contact", "footer", "gdpr", "foot",
    "footnote", "masthead", "media", "meta", "outbrain", "promo", "related", "scroll", "share",
    "shoutbox", "sidebar", "skyscraper", "sponsor", "shopping", "tags", "widget", "byline",
};

// Elements never shown in the reader.
bool is_junk_tag(const std::string& tag) {
    static const std::unordered_set<std::string> tags = {
        "script", "style", "noscript", "template", "iframe", "svg", "math", "canvas", "button",
        "input", "select", "option", "textarea", "nav", "aside", "footer", "object", "embed",
        "audio", "video", "head", "link", "meta", "title", "label", "dialog", "noembed",
        "noframes", "map", "form-button",
    };
    return tags.count(tag) > 0;
}

std::string class_and_id(const Node& node) {
    return lower(node.attr_or("class") + " " + node.attr_or("id"));
}

bool is_hidden(const Node& node) {
    if (node.attr("hidden")) return true;
    if (node.attr_or("aria-hidden") == "true") return true;
    std::string style = lower(node.attr_or("style"));
    style.erase(std::remove_if(style.begin(), style.end(), is_space), style.end());
    return style.find("display:none") != std::string::npos ||
           style.find("visibility:hidden") != std::string::npos;
}

bool is_unlikely(const Node& node) {
    if (node.tag == "body" || node.tag == "a" || node.tag == "html" || node.tag == "article" ||
        node.tag == "main") {
        return false;
    }
    const std::string role = lower(node.attr_or("role"));
    if (role == "menu" || role == "menubar" || role == "complementary" || role == "navigation" ||
        role == "alert" || role == "alertdialog" || role == "dialog" || role == "banner" ||
        role == "contentinfo") {
        return true;
    }
    const std::string names = class_and_id(node);
    if (names.size() <= 1) return false;
    return contains_any(names, kUnlikely, std::size(kUnlikely)) &&
           !contains_any(names, kMaybe, std::size(kMaybe));
}

// Marks junk, hidden and unlikely nodes as removed. Anything inside a table
// or code block is kept (layout tables, code listings).
void prune(Node* node, bool in_keep) {
    for (auto* child : node->children) {
        if (child->is_text()) continue;
        const bool keep = in_keep || child->tag == "table" || child->tag == "pre" || child->tag == "code";
        if (is_junk_tag(child->tag) || is_hidden(*child) || (!in_keep && is_unlikely(*child))) {
            child->removed = true;
            continue;
        }
        prune(child, keep);
    }
}

size_t visible_length(const std::string& raw) {
    size_t len = 0;
    bool space = true;
    for (char c : raw) {
        if (is_space(c)) {
            if (!space) ++len;
            space = true;
        } else {
            ++len;
            space = false;
        }
    }
    return len;
}

// Text length and linked-text length of each node, bottom up.
void measure(Node* node) {
    node->text_len = 0;
    node->link_len = 0;
    if (node->is_text()) {
        node->text_len = visible_length(node->text);
        return;
    }
    for (auto* child : node->children) {
        if (child->removed) continue;
        measure(child);
        node->text_len += child->text_len;
        node->link_len += child->link_len;
    }
    if (node->tag == "a") node->link_len = node->text_len;
}

double link_density(const Node& node) {
    return node.text_len == 0 ? 0.0 : static_cast<double>(node.link_len) / node.text_len;
}

void inner_text(const Node& node, std::string& out) {
    if (node.removed) return;
    if (node.is_text()) {
        out += node.text;
        return;
    }
    for (const auto* child : node.children) {
        inner_text(*child, out);
        if (!child->is_text() && (child->tag == "br" || child->tag == "p" || child->tag == "div" ||
                                  child->tag == "li")) {
            out += ' ';
        }
    }
}

std::string inner_text(const Node& node) {
    std::string out;
    inner_text(node, out);
    return collapse(decode_entities(out));
}

int class_weight(const Node& node) {
    const std::string names = class_and_id(node);
    if (names.size() <= 1) return 0;
    int weight = 0;
    if (contains_any(names, kNegative, std::size(kNegative))) weight -= 25;
    if (contains_any(names, kPositive, std::size(kPositive))) weight += 25;
    return weight;
}

void init_score(Node* node) {
    if (node->scored) return;
    node->scored = true;
    double score = 0;
    const auto& t = node->tag;
    if (t == "div" || t == "article" || t == "main" || t == "section") score += 5;
    else if (t == "pre" || t == "td" || t == "blockquote") score += 3;
    else if (t == "address" || t == "ol" || t == "ul" || t == "dl" || t == "dd" || t == "dt" ||
             t == "li" || t == "form") score -= 3;
    else if ((t.size() == 2 && t[0] == 'h' && t[1] >= '1' && t[1] <= '6') || t == "th") score -= 5;
    if (t == "article") score += 10;
    node->score = score + class_weight(*node);
}

bool is_block_tag(const std::string& tag) {
    static const std::unordered_set<std::string> tags = {
        "address", "article", "aside", "blockquote", "dl", "div", "fieldset", "figure", "footer",
        "form", "h1", "h2", "h3", "h4", "h5", "h6", "header", "hr", "li", "main", "nav", "ol",
        "p", "pre", "section", "table", "ul", "img", "picture", "tr", "td",
    };
    return tags.count(tag) > 0;
}

bool has_block_child(const Node& node) {
    for (const auto* child : node.children) {
        if (!child->is_text() && !child->removed && is_block_tag(child->tag)) return true;
    }
    return false;
}

void collect_scorables(Node* node, std::vector<Node*>& out) {
    for (auto* child : node->children) {
        if (child->is_text() || child->removed) continue;
        const auto& t = child->tag;
        if (t == "p" || t == "pre" || t == "td" ||
            ((t == "div" || t == "section") && !has_block_child(*child) && child->text_len > 0)) {
            out.push_back(child);
        }
        collect_scorables(child, out);
    }
}

Node* find_first(Node* node, const char* tag) {
    for (auto* child : node->children) {
        if (child->is_text() || child->removed) continue;
        if (child->tag == tag) return child;
        if (auto* found = find_first(child, tag)) return found;
    }
    return nullptr;
}

double adjusted(const Node& node) { return node.score * (1.0 - link_density(node)); }

Node* pick_top(Node* root, std::vector<Node*>& candidates) {
    std::vector<Node*> scorables;
    collect_scorables(root, scorables);
    for (auto* node : scorables) {
        const std::string text = inner_text(*node);
        if (text.size() < 25) continue;
        double score = 1;
        score += static_cast<double>(std::count(text.begin(), text.end(), ','));
        score += std::min<double>(static_cast<double>(text.size() / 100), 3.0);
        Node* ancestor = node->parent;
        for (int level = 0; ancestor && ancestor->tag != "#root" && level < 3; ++level) {
            if (!ancestor->scored) {
                init_score(ancestor);
                candidates.push_back(ancestor);
            }
            const double divider = level == 0 ? 1 : level == 1 ? 2 : level * 3;
            ancestor->score += score / divider;
            ancestor = ancestor->parent;
        }
    }
    Node* top = nullptr;
    for (auto* candidate : candidates) {
        if (!top || adjusted(*candidate) > adjusted(*top)) top = candidate;
    }
    if (!top) {
        top = find_first(root, "article");
        if (!top) top = find_first(root, "body");
        if (!top) top = root;
        return top;
    }
    // Climb while the parent holds most of the same content (articles split
    // into several sections scored separately).
    while (top->parent && top->parent->tag != "#root" && top->parent->tag != "body" &&
           top->parent->tag != "html") {
        Node* parent = top->parent;
        size_t element_children = 0;
        for (const auto* child : parent->children) {
            if (!child->is_text() && !child->removed) ++element_children;
        }
        const bool only_child = element_children == 1;
        if (!only_child && (!parent->scored || adjusted(*parent) < adjusted(*top))) break;
        top = parent;
    }
    return top;
}

size_t count_tag(const Node& node, const char* tag);

// The top candidate plus siblings that look like part of the same article.
std::vector<Node*> article_nodes(Node* top) {
    if (!top->parent || top->tag == "#root" || top->tag == "body") return {top};
    const double threshold = std::max(10.0, adjusted(*top) * 0.2);
    const std::string top_class = top->attr_or("class");
    std::vector<Node*> nodes;
    for (auto* sibling : top->parent->children) {
        if (sibling->removed || sibling->is_text()) continue;
        if (sibling == top) {
            nodes.push_back(sibling);
            continue;
        }
        double bonus = 0;
        if (!top_class.empty() && sibling->attr_or("class") == top_class) bonus += adjusted(*top) * 0.2;
        if (sibling->scored && adjusted(*sibling) + bonus >= threshold) {
            nodes.push_back(sibling);
        } else if ((sibling->tag == "figure" || sibling->tag == "picture" || sibling->tag == "img" ||
                    sibling->tag == "div") &&
                   (sibling->tag == "img" || count_tag(*sibling, "img") > 0) && sibling->text_len < 300 &&
                   class_weight(*sibling) >= 0 && link_density(*sibling) < 0.5) {
            // A lead picture next to the text.
            nodes.push_back(sibling);
        } else if (sibling->tag == "p") {
            const double density = link_density(*sibling);
            const std::string text = inner_text(*sibling);
            if ((text.size() > 80 && density < 0.25) ||
                (!text.empty() && text.size() <= 80 && density == 0 && text.find(". ") != std::string::npos)) {
                nodes.push_back(sibling);
            }
        }
    }
    return nodes;
}

size_t count_tag(const Node& node, const char* tag) {
    size_t count = 0;
    for (const auto* child : node.children) {
        if (child->is_text() || child->removed) continue;
        if (child->tag == tag) ++count;
        count += count_tag(*child, tag);
    }
    return count;
}

// Drops link farms, share bars and the like inside the chosen content.
void clean_conditionally(Node* node) {
    for (auto* child : node->children) {
        if (child->is_text() || child->removed) continue;
        const auto& t = child->tag;
        if (t == "div" || t == "section" || t == "ul" || t == "ol" || t == "table" || t == "header" ||
            t == "form" || t == "fieldset") {
            const int weight = class_weight(*child);
            const double density = link_density(*child);
            const std::string text = inner_text(*child);
            const size_t commas = static_cast<size_t>(std::count(text.begin(), text.end(), ','));
            bool drop = false;
            if (weight < 0 && text.size() < 2000) drop = true;
            else if (commas < 10) {
                const size_t p = count_tag(*child, "p");
                const size_t img = count_tag(*child, "img");
                const size_t inputs = count_tag(*child, "input");
                if (img > 1 && p == 0 && text.size() < 100 && t != "ul" && t != "ol" && count_tag(*child, "figure") == 0 &&
                    count_tag(*child, "figcaption") == 0) {
                    drop = false;  // a gallery: keep the pictures
                } else if (inputs > p / 3 + 1) {
                    drop = true;
                } else if (density > 0.5 && weight < 25) {
                    drop = true;
                } else if (density > 0.33 && text.size() < 300 && weight <= 0 && t != "table") {
                    drop = true;
                }
            }
            if (drop) {
                child->removed = true;
                continue;
            }
        }
        clean_conditionally(child);
    }
}

// ---------------------------------------------------------------------------
// DOM -> blocks

std::string first_srcset_url(const std::string& srcset) {
    // "a.jpg 1x, b.jpg 2x" -> the largest that is not huge is overkill; the
    // first candidate is fine for a 320 px screen.
    const std::string value = trim(srcset);
    size_t end = 0;
    while (end < value.size() && !is_space(value[end]) && value[end] != ',') ++end;
    return value.substr(0, end);
}

class BlockWriter {
public:
    BlockWriter(Article& article, const std::string& base, size_t max_chars)
        : article_(article), base_(base), max_chars_(max_chars) {}

    void write(const Node& node) {
        if (full()) return;
        if (node.removed) return;
        if (node.is_text()) {
            add_text(node.text);
            return;
        }
        const auto& t = node.tag;
        if (is_junk_tag(t)) return;
        if (t == "br") {
            if (!buffer_.empty() && buffer_.back() != '\n') buffer_ += '\n';
            return;
        }
        if (t.size() == 2 && t[0] == 'h' && t[1] >= '1' && t[1] <= '6') {
            flush();
            const std::string text = inner_text(node);
            collect_links(node);
            if (!text.empty()) push({Block::Kind::Heading, text, "", t[1] - '0'});
            return;
        }
        if (t == "img") {
            image(node);
            return;
        }
        if (t == "pre") {
            flush();
            std::string raw;
            raw_text(node, raw);
            raw = decode_entities(raw);
            while (!raw.empty() && (raw.back() == '\n' || raw.back() == ' ')) raw.pop_back();
            while (!raw.empty() && raw.front() == '\n') raw.erase(raw.begin());
            if (!raw.empty()) push({Block::Kind::Code, raw, "", 0});
            return;
        }
        if (t == "a") {
            const std::string href = node.attr_or("href");
            const std::string url = resolve_url(base_, decode_entities(href));
            const std::string text = inner_text(node);
            if (!url.empty()) add_link(text.empty() ? url : text, url);
            children(node);
            return;
        }
        if (t == "ul" || t == "ol") {
            flush();
            const bool ordered = t == "ol";
            int number = 1;
            if (const auto* start = node.attr("start")) number = std::atoi(start->c_str());
            ++list_depth_;
            for (const auto* child : node.children) {
                if (child->removed) continue;
                if (!child->is_text() && child->tag == "li") {
                    pending_prefix_ = ordered ? std::to_string(number++) + ". " : "• ";
                    context_.push_back(Block::Kind::ListItem);
                    children(*child);
                    flush();
                    context_.pop_back();
                    pending_prefix_.clear();
                } else {
                    write(*child);
                }
            }
            flush();
            --list_depth_;
            return;
        }
        if (t == "blockquote") {
            flush();
            context_.push_back(Block::Kind::Quote);
            children(node);
            flush();
            context_.pop_back();
            return;
        }
        if (t == "figcaption") {
            flush();
            context_.push_back(Block::Kind::Caption);
            children(node);
            flush();
            context_.pop_back();
            return;
        }
        if (t == "tr") {
            flush();
            std::string row;
            bool long_cells = false;
            for (const auto* cell : node.children) {
                if (cell->removed || cell->is_text()) continue;
                if (cell->text_len > 300 || has_block_child(*cell)) long_cells = true;
            }
            if (long_cells) {
                children(node);
                flush();
                return;
            }
            for (const auto* cell : node.children) {
                if (cell->removed || cell->is_text()) continue;
                const std::string text = inner_text(*cell);
                collect_links(*cell);
                if (text.empty()) continue;
                if (!row.empty()) row += "  |  ";
                row += text;
            }
            if (!row.empty()) push({current_kind(), row, "", 0});
            return;
        }
        if (t == "dt") {
            flush();
            children(node);
            flush();
            return;
        }
        if (t == "dd") {
            flush();
            context_.push_back(Block::Kind::Quote);
            children(node);
            flush();
            context_.pop_back();
            return;
        }
        if (t == "hr") {
            flush();
            return;
        }
        if (is_block_tag(t) || t == "figure" || t == "center" || t == "details" || t == "summary" ||
            t == "body" || t == "html" || t == "#root" || t == "picture" || t == "tbody" ||
            t == "thead" || t == "caption" || t == "dl") {
            flush();
            children(node);
            flush();
            return;
        }
        children(node);  // inline: span, em, strong, code, ...
    }

    void finish() { flush(); }

private:
    bool full() const { return article_.text_chars >= max_chars_; }

    Block::Kind current_kind() const {
        return context_.empty() ? Block::Kind::Paragraph : context_.back();
    }

    void children(const Node& node) {
        for (const auto* child : node.children) write(*child);
    }

    static void raw_text(const Node& node, std::string& out) {
        if (node.removed) return;
        if (node.is_text()) {
            out += node.text;
            return;
        }
        if (node.tag == "br") out += '\n';
        for (const auto* child : node.children) raw_text(*child, out);
    }

    void add_text(const std::string& raw) {
        const std::string text = decode_entities(raw);
        for (char c : text) {
            if (is_space(c)) {
                if (!buffer_.empty() && buffer_.back() != ' ' && buffer_.back() != '\n') buffer_ += ' ';
            } else {
                buffer_ += c;
            }
        }
    }

    void collect_links(const Node& node) {
        if (node.removed || node.is_text()) return;
        if (node.tag == "a") {
            const std::string url = resolve_url(base_, decode_entities(node.attr_or("href")));
            if (!url.empty()) {
                const std::string text = inner_text(node);
                add_link(text.empty() ? url : text, url);
            }
            return;
        }
        for (const auto* child : node.children) collect_links(*child);
    }

    void add_link(const std::string& text, const std::string& url) {
        // Skip links back to this page (table of contents anchors).
        const auto strip_fragment = [](const std::string& u) { return u.substr(0, u.find('#')); };
        if (strip_fragment(url) == strip_fragment(base_)) return;
        if (!seen_links_.insert(url).second) return;
        if (article_.links.size() >= 300) return;
        article_.links.push_back({text, url});
    }

    void image(const Node& node) {
        std::string src;
        for (const char* name : {"data-src", "data-lazy-src", "data-original", "data-url", "src"}) {
            const std::string value = trim(node.attr_or(name));
            if (!value.empty() && value.rfind("data:", 0) != 0) {
                src = value;
                break;
            }
        }
        if (src.empty()) {
            for (const char* name : {"data-srcset", "srcset"}) {
                const std::string value = first_srcset_url(node.attr_or(name));
                if (!value.empty() && value.rfind("data:", 0) != 0) {
                    src = value;
                    break;
                }
            }
        }
        if (src.empty()) return;
        const auto tiny = [&](const char* attr) {
            const auto* value = node.attr(attr);
            if (!value || value->empty()) return false;
            const int px = std::atoi(value->c_str());
            return px > 0 && px < 48;
        };
        if (tiny("width") || tiny("height")) return;  // icons, tracking pixels
        const std::string url = resolve_url(base_, decode_entities(src));
        if (url.empty() || !seen_images_.insert(url).second) return;
        flush();
        push({Block::Kind::Image, collapse(decode_entities(node.attr_or("alt"))), url, 0});
    }

    void flush() {
        // Trim spaces around line breaks.
        std::string text;
        text.reserve(buffer_.size());
        for (size_t i = 0; i < buffer_.size(); ++i) {
            const char c = buffer_[i];
            if (c == ' ' && (text.empty() || text.back() == '\n' ||
                             (i + 1 < buffer_.size() && buffer_[i + 1] == '\n'))) {
                continue;
            }
            text += c;
        }
        buffer_.clear();
        text = trim(text);
        if (text.empty()) return;
        const Block::Kind kind = current_kind();
        if (kind == Block::Kind::ListItem && !pending_prefix_.empty()) {
            text = pending_prefix_ + text;
            pending_prefix_.clear();
        }
        push({kind, text, "", kind == Block::Kind::ListItem ? std::max(0, list_depth_ - 1) : 0});
    }

    void push(Block block) {
        if (full()) {
            article_.truncated = true;
            return;
        }
        article_.text_chars += block.text.size();
        article_.blocks.push_back(std::move(block));
        if (full()) article_.truncated = true;
    }

    Article& article_;
    const std::string& base_;
    size_t max_chars_;
    std::string buffer_;
    std::vector<Block::Kind> context_;
    std::string pending_prefix_;
    int list_depth_{0};
    std::unordered_set<std::string> seen_links_;
    std::unordered_set<std::string> seen_images_;
};

// ---------------------------------------------------------------------------
// Metadata

void read_meta(const Node& node, Article& article, std::string& og_title, std::string& h1) {
    if (node.is_text()) return;
    if (node.tag == "meta") {
        const std::string key = lower(node.attr_or("property").empty() ? node.attr_or("name")
                                                                        : node.attr_or("property"));
        const std::string content = collapse(decode_entities(node.attr_or("content")));
        if (content.empty()) return;
        if ((key == "og:title" || key == "twitter:title") && og_title.empty()) og_title = content;
        else if (key == "og:site_name" && article.site_name.empty()) article.site_name = content;
        else if ((key == "author" || key == "article:author" || key == "dc.creator" ||
                  key == "parsely-author" || key == "sailthru.author") &&
                 article.byline.empty() && content.rfind("http", 0) != 0) {
            article.byline = content;
        } else if ((key == "article:published_time" || key == "date" || key == "dc.date" ||
                    key == "parsely-pub-date" || key == "og:article:published_time") &&
                   article.published.empty()) {
            article.published = content;
        } else if ((key == "og:description" || key == "description" || key == "twitter:description") &&
                   article.excerpt.empty()) {
            article.excerpt = content;
        }
        return;
    }
    if (node.removed && node.tag != "header") return;
    if (node.tag == "h1" && h1.empty()) h1 = inner_text(node);
    if (article.byline.empty() && node.tag != "html" && node.tag != "body") {
        const std::string names = class_and_id(node);
        const bool rel_author = lower(node.attr_or("rel")) == "author" ||
                                lower(node.attr_or("itemprop")).find("author") != std::string::npos;
        if (rel_author || names.find("byline") != std::string::npos) {
            const std::string text = inner_text(node);
            if (text.size() >= 3 && text.size() <= 100) article.byline = text;
        }
    }
    for (const auto* child : node.children) read_meta(*child, article, og_title, h1);
}

std::string clean_title(const std::string& raw_title, const std::string& og_title, const std::string& h1) {
    if (!og_title.empty()) return og_title;
    std::string title = collapse(decode_entities(raw_title));
    if (!h1.empty() && title.find(h1) != std::string::npos) return h1;
    // "Article name | Site" -> "Article name" when the first part is long enough.
    for (const char* sep : {" | ", " - ", " – ", " — ", " :: ", " » "}) {
        const size_t at = title.rfind(sep);
        if (at != std::string::npos && at > 0) {
            const std::string head = title.substr(0, at);
            if (std::count(head.begin(), head.end(), ' ') >= 2) return head;
        }
    }
    return title.empty() ? h1 : title;
}

bool same_text(const std::string& a, const std::string& b) {
    return lower(collapse(a)) == lower(collapse(b));
}

} // namespace

// ---------------------------------------------------------------------------

std::string decode_entities(const std::string& in) {
    static const std::pair<const char*, uint32_t> kNamed[] = {
        {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '},
        {"ndash", 0x2013}, {"mdash", 0x2014}, {"hellip", 0x2026}, {"lsquo", 0x2018},
        {"rsquo", 0x2019}, {"sbquo", 0x201A}, {"ldquo", 0x201C}, {"rdquo", 0x201D},
        {"bdquo", 0x201E}, {"laquo", 0x00AB}, {"raquo", 0x00BB}, {"lsaquo", 0x2039},
        {"rsaquo", 0x203A}, {"copy", 0x00A9}, {"reg", 0x00AE}, {"trade", 0x2122},
        {"bull", 0x2022}, {"middot", 0x00B7}, {"times", 0x00D7}, {"divide", 0x00F7},
        {"deg", 0x00B0}, {"plusmn", 0x00B1}, {"frac12", 0x00BD}, {"frac14", 0x00BC},
        {"frac34", 0x00BE}, {"sup2", 0x00B2}, {"sup3", 0x00B3}, {"micro", 0x00B5},
        {"para", 0x00B6}, {"sect", 0x00A7}, {"euro", 0x20AC}, {"pound", 0x00A3},
        {"yen", 0x00A5}, {"cent", 0x00A2}, {"dagger", 0x2020}, {"Dagger", 0x2021},
        {"prime", 0x2032}, {"Prime", 0x2033}, {"larr", 0x2190}, {"rarr", 0x2192},
        {"uarr", 0x2191}, {"darr", 0x2193}, {"harr", 0x2194}, {"rArr", 0x21D2},
        {"minus", 0x2212}, {"le", 0x2264}, {"ge", 0x2265}, {"ne", 0x2260}, {"asymp", 0x2248},
        {"infin", 0x221E}, {"shy", 0x00AD}, {"zwj", 0x200D}, {"zwnj", 0x200C},
        {"thinsp", 0x2009}, {"ensp", 0x2002}, {"emsp", 0x2003}, {"iexcl", 0x00A1},
        {"iquest", 0x00BF}, {"szlig", 0x00DF}, {"agrave", 0x00E0}, {"aacute", 0x00E1},
        {"acirc", 0x00E2}, {"atilde", 0x00E3}, {"auml", 0x00E4}, {"aring", 0x00E5},
        {"aelig", 0x00E6}, {"ccedil", 0x00E7}, {"egrave", 0x00E8}, {"eacute", 0x00E9},
        {"ecirc", 0x00EA}, {"euml", 0x00EB}, {"igrave", 0x00EC}, {"iacute", 0x00ED},
        {"icirc", 0x00EE}, {"iuml", 0x00EF}, {"ntilde", 0x00F1}, {"ograve", 0x00F2},
        {"oacute", 0x00F3}, {"ocirc", 0x00F4}, {"otilde", 0x00F5}, {"ouml", 0x00F6},
        {"oslash", 0x00F8}, {"ugrave", 0x00F9}, {"uacute", 0x00FA}, {"ucirc", 0x00FB},
        {"uuml", 0x00FC}, {"yacute", 0x00FD}, {"yuml", 0x00FF}, {"Agrave", 0x00C0},
        {"Aacute", 0x00C1}, {"Acirc", 0x00C2}, {"Atilde", 0x00C3}, {"Auml", 0x00C4},
        {"Aring", 0x00C5}, {"AElig", 0x00C6}, {"Ccedil", 0x00C7}, {"Egrave", 0x00C8},
        {"Eacute", 0x00C9}, {"Ecirc", 0x00CA}, {"Euml", 0x00CB}, {"Iacute", 0x00CD},
        {"Ntilde", 0x00D1}, {"Oacute", 0x00D3}, {"Ouml", 0x00D6}, {"Oslash", 0x00D8},
        {"Uacute", 0x00DA}, {"Uuml", 0x00DC}, {"oelig", 0x0153}, {"OElig", 0x0152},
        {"scaron", 0x0161}, {"Scaron", 0x0160}, {"alpha", 0x03B1}, {"beta", 0x03B2},
        {"gamma", 0x03B3}, {"delta", 0x03B4}, {"pi", 0x03C0}, {"mu", 0x03BC},
        {"sigma", 0x03C3}, {"omega", 0x03C9}, {"lambda", 0x03BB}, {"theta", 0x03B8},
        {"hearts", 0x2665}, {"check", 0x2713}, {"star", 0x2606},
    };
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size();) {
        if (in[i] != '&') {
            out += in[i++];
            continue;
        }
        const size_t semi = in.find(';', i + 1);
        if (semi == std::string::npos || semi - i > 12 || semi == i + 1) {
            out += in[i++];
            continue;
        }
        const std::string name = in.substr(i + 1, semi - i - 1);
        if (name[0] == '#') {
            uint32_t cp = 0;
            bool ok = name.size() > 1;
            const bool hex = ok && (name[1] == 'x' || name[1] == 'X');
            for (size_t k = hex ? 2 : 1; ok && k < name.size(); ++k) {
                const char c = name[k];
                if (hex && std::isxdigit(static_cast<unsigned char>(c))) {
                    cp = cp * 16 + static_cast<uint32_t>(std::isdigit(static_cast<unsigned char>(c))
                                                             ? c - '0'
                                                             : std::tolower(c) - 'a' + 10);
                } else if (!hex && std::isdigit(static_cast<unsigned char>(c))) {
                    cp = cp * 10 + static_cast<uint32_t>(c - '0');
                } else {
                    ok = false;
                }
                if (cp > 0x10FFFF) ok = false;
            }
            if (hex && name.size() == 2) ok = false;
            if (ok) {
                if (cp >= 0x80 && cp <= 0x9F) cp = kCp1252High[cp - 0x80];
                if (cp == 0xA0) cp = ' ';
                append_utf8(out, cp);
                i = semi + 1;
                continue;
            }
        } else {
            bool matched = false;
            for (const auto& [entity, cp] : kNamed) {
                if (name == entity) {
                    if (cp != 0x00AD) append_utf8(out, cp);  // soft hyphens are dropped
                    matched = true;
                    break;
                }
            }
            if (matched) {
                i = semi + 1;
                continue;
            }
        }
        out += in[i++];
    }
    // U+00A0 written directly in UTF-8 becomes a plain space too.
    std::string result;
    result.reserve(out.size());
    for (size_t i = 0; i < out.size(); ++i) {
        if (static_cast<unsigned char>(out[i]) == 0xC2 && i + 1 < out.size() &&
            static_cast<unsigned char>(out[i + 1]) == 0xA0) {
            result += ' ';
            ++i;
        } else {
            result += out[i];
        }
    }
    return result;
}

std::string detect_charset(const std::string& content_type, const std::string& body) {
    const auto charset_in = [](const std::string& text) -> std::string {
        const std::string lowered = lower(text);
        const size_t at = lowered.find("charset");
        if (at == std::string::npos) return "";
        size_t i = at + 7;
        while (i < lowered.size() && (is_space(lowered[i]) || lowered[i] == '=' || lowered[i] == '"' ||
                                      lowered[i] == '\'')) {
            ++i;
        }
        size_t end = i;
        while (end < lowered.size() &&
               (std::isalnum(static_cast<unsigned char>(lowered[end])) || lowered[end] == '-' ||
                lowered[end] == '_')) {
            ++end;
        }
        return lowered.substr(i, end - i);
    };
    std::string charset = charset_in(content_type);
    if (!charset.empty()) return charset;
    // <meta charset="..."> or http-equiv, within the first few KB.
    const std::string head = body.substr(0, std::min<size_t>(body.size(), 4096));
    const std::string lowered = lower(head);
    size_t at = 0;
    while ((at = lowered.find("<meta", at)) != std::string::npos) {
        const size_t end = lowered.find('>', at);
        if (end == std::string::npos) break;
        charset = charset_in(head.substr(at, end - at));
        if (!charset.empty()) return charset;
        at = end;
    }
    return "";
}

std::string to_utf8(const std::string& body, const std::string& charset) {
    const std::string cs = lower(charset);
    const bool single_byte = cs == "iso-8859-1" || cs == "latin1" || cs == "latin-1" ||
                             cs == "windows-1252" || cs == "cp1252" || cs == "us-ascii" ||
                             cs == "iso-8859-15" || cs == "ascii";
    std::string out;
    out.reserve(body.size() + body.size() / 8);
    if (single_byte) {
        for (unsigned char c : body) {
            if (c < 0x80) out += static_cast<char>(c);
            else if (c < 0xA0) append_utf8(out, kCp1252High[c - 0x80]);
            else append_utf8(out, c);
        }
        return out;
    }
    // Validate UTF-8, replacing bad sequences.
    const size_t n = body.size();
    for (size_t i = 0; i < n;) {
        const auto c = static_cast<unsigned char>(body[i]);
        size_t len = 0;
        uint32_t cp = 0;
        if (c < 0x80) {
            out += static_cast<char>(c);
            ++i;
            continue;
        }
        if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; }
        else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; }
        bool ok = len > 0 && i + len <= n;
        for (size_t k = 1; ok && k < len; ++k) {
            const auto cc = static_cast<unsigned char>(body[i + k]);
            if ((cc & 0xC0) != 0x80) ok = false;
            else cp = (cp << 6) | (cc & 0x3F);
        }
        if (ok && ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && cp < 0x10000) ||
                   cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))) {
            ok = false;
        }
        if (ok) {
            out.append(body, i, len);
            i += len;
        } else {
            append_utf8(out, 0xFFFD);
            ++i;
        }
    }
    return out;
}

std::string resolve_url(const std::string& base, const std::string& href_in) {
    std::string href = trim(href_in);
    // Strip characters browsers ignore inside URLs.
    href.erase(std::remove_if(href.begin(), href.end(), [](char c) { return c == '\n' || c == '\r' || c == '\t'; }),
               href.end());
    if (href.empty() || href[0] == '#') return "";

    // Absolute URL with a scheme.
    size_t colon = href.find(':');
    if (colon != std::string::npos && colon > 0) {
        bool scheme = std::isalpha(static_cast<unsigned char>(href[0]));
        for (size_t k = 1; scheme && k < colon; ++k) {
            const char c = href[k];
            if (!std::isalnum(static_cast<unsigned char>(c)) && c != '+' && c != '-' && c != '.') scheme = false;
        }
        if (scheme) {
            const std::string name = lower(href.substr(0, colon));
            if (name == "http" || name == "https") return href;
            return "";  // mailto:, javascript:, data:, tel:, ...
        }
    }

    const size_t scheme_end = base.find("://");
    if (scheme_end == std::string::npos) return "";
    const std::string scheme = base.substr(0, scheme_end);
    const size_t host_start = scheme_end + 3;
    size_t path_start = base.find_first_of("/?#", host_start);
    if (path_start == std::string::npos) path_start = base.size();
    const std::string origin = base.substr(0, path_start);

    if (href.rfind("//", 0) == 0) return scheme + ":" + href;
    if (href[0] == '/') return origin + href;

    std::string base_path = base.substr(path_start);
    const size_t cut = base_path.find_first_of("?#");
    const std::string base_query_less = cut == std::string::npos ? base_path : base_path.substr(0, cut);
    if (href[0] == '?') return origin + (base_query_less.empty() ? "/" : base_query_less) + href;

    std::string dir = base_query_less;
    const size_t slash = dir.rfind('/');
    dir = slash == std::string::npos ? "/" : dir.substr(0, slash + 1);

    // Join and remove dot segments.
    std::string path = dir + href;
    std::string suffix;
    const size_t q = path.find_first_of("?#");
    if (q != std::string::npos) {
        suffix = path.substr(q);
        path = path.substr(0, q);
    }
    std::vector<std::string> segments;
    size_t pos = 1;  // path always starts with '/'
    bool trailing_slash = false;
    while (pos <= path.size()) {
        const size_t next = path.find('/', pos);
        const std::string segment = path.substr(pos, (next == std::string::npos ? path.size() : next) - pos);
        trailing_slash = next == std::string::npos ? (segment == "." || segment == "..") : false;
        if (segment == "..") {
            if (!segments.empty()) segments.pop_back();
        } else if (segment != "." && !(segment.empty() && next != std::string::npos)) {
            segments.push_back(segment);
        }
        if (next == std::string::npos) break;
        pos = next + 1;
        if (pos == path.size()) {
            trailing_slash = true;
            break;
        }
    }
    std::string joined;
    for (const auto& segment : segments) {
        if (segment.empty()) continue;
        joined += "/" + segment;
    }
    if (joined.empty() || trailing_slash) joined += "/";
    return origin + joined + suffix;
}

Article extract(const std::string& html, const std::string& page_url, size_t max_chars) {
    Article article;
    Parser parser(html);
    parser.run();
    Node* root = parser.root();

    std::string og_title, h1;
    read_meta(*root, article, og_title, h1);
    article.title = clean_title(parser.title(), og_title, h1);

    prune(root, false);
    measure(root);
    std::vector<Node*> candidates;
    Node* top = pick_top(root, candidates);
    auto nodes = article_nodes(top);
    for (auto* node : nodes) {
        clean_conditionally(node);
    }
    measure(root);

    BlockWriter writer(article, page_url, max_chars);
    for (auto* node : nodes) writer.write(*node);
    writer.finish();

    // The page's own heading repeats the title shown above the article.
    while (!article.blocks.empty() && article.blocks.front().kind == Block::Kind::Heading &&
           same_text(article.blocks.front().text, article.title)) {
        article.blocks.erase(article.blocks.begin());
    }
    if (article.title.empty() && !article.blocks.empty() && article.blocks.front().kind == Block::Kind::Heading) {
        article.title = article.blocks.front().text;
        article.blocks.erase(article.blocks.begin());
    }
    // A byline paragraph that repeats the byline.
    if (!article.byline.empty()) {
        for (size_t i = 0; i < article.blocks.size() && i < 3; ++i) {
            if (same_text(article.blocks[i].text, article.byline)) {
                article.blocks.erase(article.blocks.begin() + static_cast<long>(i));
                break;
            }
        }
    }
    if (article.site_name.empty()) article.site_name = text::url_domain(page_url);
    return article;
}

std::vector<Link> markdown_links(const std::string& md) {
    std::vector<Link> links;
    std::unordered_set<std::string> seen;
    const auto add = [&](std::string label, std::string url) {
        url = trim(url);
        if (!url.empty() && url.front() == '<' && url.back() == '>') url = url.substr(1, url.size() - 2);
        if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) return;
        if (!seen.insert(url).second) return;
        label = text::single_line(text::markdown_to_plain(label));
        if (label.empty()) label = url;
        links.push_back({label, url});
    };
    // Trims sentence punctuation (and an unbalanced closing parenthesis) off a bare URL.
    const auto trim_bare = [](std::string url) {
        while (!url.empty()) {
            const char c = url.back();
            if (c == '.' || c == ',' || c == ';' || c == ':' || c == '!' || c == '?' || c == '\'' ||
                c == '"' || c == '*' || c == '_') {
                url.pop_back();
            } else if (c == ')' && std::count(url.begin(), url.end(), '(') < std::count(url.begin(), url.end(), ')')) {
                url.pop_back();
            } else {
                break;
            }
        }
        return url;
    };

    const size_t n = md.size();
    size_t i = 0;
    while (i < n) {
        const char c = md[i];
        if (c == '[' ) {
            const bool image = i > 0 && md[i - 1] == '!';
            // Find the matching ']' (labels may nest brackets).
            int depth = 0;
            size_t j = i;
            for (; j < n; ++j) {
                if (md[j] == '[') ++depth;
                else if (md[j] == ']' && --depth == 0) break;
                else if (md[j] == '\n' && j + 1 < n && md[j + 1] == '\n') break;
            }
            if (j < n && md[j] == ']' && j + 1 < n && md[j + 1] == '(') {
                int parens = 0;
                size_t k = j + 1;
                for (; k < n; ++k) {
                    if (md[k] == '(') ++parens;
                    else if (md[k] == ')' && --parens == 0) break;
                    else if (md[k] == '\n') break;
                }
                if (k < n && md[k] == ')') {
                    std::string target = md.substr(j + 2, k - j - 2);
                    // [label](url "title")
                    const size_t space = target.find_first_of(" \t");
                    if (space != std::string::npos) target = target.substr(0, space);
                    const std::string label = md.substr(i + 1, j - i - 1);
                    if (!image) {
                        // Links inside the label (a linked image) come first.
                        for (auto& inner : markdown_links(label)) {
                            if (seen.insert(inner.url).second) links.push_back(std::move(inner));
                        }
                        add(label, target);
                    }
                    i = k + 1;
                    continue;
                }
            }
            ++i;
            continue;
        }
        if (c == '<' && (md.compare(i + 1, 7, "http://") == 0 || md.compare(i + 1, 8, "https://") == 0)) {
            const size_t end = md.find('>', i);
            if (end != std::string::npos) {
                const std::string url = md.substr(i + 1, end - i - 1);
                add(url, url);
                i = end + 1;
                continue;
            }
        }
        if ((c == 'h' || c == 'H') && (md.compare(i, 7, "http://") == 0 || md.compare(i, 8, "https://") == 0) &&
            (i == 0 || !std::isalnum(static_cast<unsigned char>(md[i - 1])))) {
            size_t end = i;
            while (end < n && !is_space(md[end]) && md[end] != '<' && md[end] != '>' && md[end] != '"' &&
                   md[end] != '[' && md[end] != ']') {
                ++end;
            }
            const std::string url = trim_bare(md.substr(i, end - i));
            add(url, url);
            i = end;
            continue;
        }
        // Skip inline code spans so URLs in code are not links.
        if (c == '`') {
            const size_t end = md.find('`', i + 1);
            if (end != std::string::npos) {
                i = end + 1;
                continue;
            }
        }
        ++i;
    }
    return links;
}

} // namespace lemmy::reader
