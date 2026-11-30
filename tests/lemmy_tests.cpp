/*
 * SPDX-License-Identifier: MIT
 *
 * Host unit tests for the Lemmy client's parsing and text helpers.
 * Run: ./build/linux-x86-64/Debug/lemmy_tests  (or ctest)
 */

#include "client.h"
#include "comment_tree.h"
#include "parse.h"
#include "text.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        ++checks;                                                                \
        if (!(cond)) {                                                           \
            ++failures;                                                          \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                        \
    } while (0)

#define CHECK_EQ(a, b)                                                           \
    do {                                                                         \
        ++checks;                                                                \
        const auto& _a = (a);                                                    \
        const auto& _b = (b);                                                    \
        if (!(_a == _b)) {                                                       \
            ++failures;                                                          \
            std::ostringstream _os;                                              \
            _os << _a << " != " << _b;                                           \
            std::fprintf(stderr, "%s:%d: CHECK_EQ failed: %s == %s (%s)\n",     \
                         __FILE__, __LINE__, #a, #b, _os.str().c_str());         \
        }                                                                        \
    } while (0)

std::string fixture(const char* name) {
    std::ifstream in(std::string(LEMMY_FIXTURES_DIR) + "/" + name);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void test_site() {
    const auto site = lemmy::parse::site(fixture("site.json"));
    CHECK_EQ(site.name, std::string("Example Lemmy"));
    CHECK_EQ(site.version, std::string("0.19.5"));
    CHECK(!site.downvotes_enabled);
    CHECK(!site.logged_in);
}

void test_post_list() {
    const auto page = lemmy::parse::post_list(fixture("post_list.json"));
    CHECK_EQ(page.posts.size(), size_t{2});
    CHECK_EQ(page.next_page, std::string("Pa102"));

    const auto& a = page.posts[0];
    CHECK_EQ(a.id, int64_t{101});
    CHECK_EQ(a.name, std::string("Hello &amp; welcome"));
    CHECK_EQ(a.url, std::string("https://www.example.com/article"));
    CHECK_EQ(a.score, int64_t{1234});
    CHECK_EQ(a.comments, int64_t{42});
    CHECK_EQ(a.my_vote, 1);
    CHECK(a.saved);
    CHECK(a.featured);
    CHECK_EQ(a.creator.handle(), std::string("alice@other.example"));
    CHECK_EQ(a.community.handle(), std::string("technology"));
    CHECK(a.community.subscribed == lemmy::SubscribedState::Subscribed);

    const auto& b = page.posts[1];
    CHECK(b.body.empty());   // null body
    CHECK(b.url.empty());    // missing url
    CHECK(b.nsfw);
    CHECK(b.locked);
    CHECK(b.read);
    CHECK(b.creator.bot);
    CHECK_EQ(b.my_vote, 0);  // missing my_vote
    CHECK_EQ(b.community.handle(), std::string("asklemmy@lemmy.ml"));
}

void test_post_detail() {
    const auto detail = lemmy::parse::post_detail(fixture("post.json"));
    CHECK_EQ(detail.post.id, int64_t{101});
    CHECK_EQ(detail.community.subscribers, int64_t{5678});
    CHECK_EQ(detail.community.description, std::string("All things tech"));
    CHECK(detail.community.subscribed == lemmy::SubscribedState::Subscribed);
}

void test_comments_and_tree() {
    auto comments = lemmy::parse::comment_list(fixture("comments.json"));
    CHECK_EQ(comments.size(), size_t{3});
    CHECK_EQ(comments[0].depth(), 0);
    CHECK_EQ(comments[1].depth(), 1);
    CHECK_EQ(comments[2].depth(), 2);
    CHECK(!comments[0].parent_id().has_value());
    CHECK_EQ(comments[1].parent_id().value_or(0), int64_t{201});
    CHECK_EQ(comments[2].parent_id().value_or(0), int64_t{202});
    CHECK(comments[2].deleted);
    CHECK_EQ(comments[1].my_vote, -1);
    CHECK_EQ(comments[1].creator.handle(), std::string("bob@lemmy.ml"));

    lemmy::CommentTree tree;
    tree.add(comments);
    auto rows = tree.rows();
    CHECK_EQ(rows.size(), size_t{3});
    CHECK_EQ(tree.top_level_count(), size_t{1});

    tree.toggle_collapsed(201);
    rows = tree.rows();
    CHECK_EQ(rows.size(), size_t{1});
    CHECK(rows[0].collapsed);
    CHECK_EQ(rows[0].hidden_replies, int64_t{2});
    tree.toggle_collapsed(201);

    // A comment claiming more children than loaded gets a "more" row.
    lemmy::Comment extra;
    extra.id = 300;
    extra.path = "0.300";
    extra.child_count = 4;
    tree.add({extra});
    rows = tree.rows();
    CHECK_EQ(rows.size(), size_t{5});
    CHECK(rows.back().kind == lemmy::CommentRow::Kind::MoreReplies);
    CHECK_EQ(rows.back().hidden_replies, int64_t{4});
    CHECK_EQ(rows.back().depth, 1);

    // Duplicates are ignored.
    tree.add({extra});
    CHECK_EQ(tree.size(), size_t{4});
}

void test_error_code() {
    CHECK_EQ(lemmy::parse::error_code(R"({"error":"couldnt_find_post"})"),
             std::string("couldnt_find_post"));
    CHECK_EQ(lemmy::parse::error_code("<html>"), std::string());
}

void test_markdown() {
    using lemmy::text::markdown_to_plain;
    CHECK_EQ(markdown_to_plain("**bold** and *it* and `code`"), std::string("bold and it and code"));
    CHECK_EQ(markdown_to_plain("see [this](https://x.y) link"), std::string("see this link"));
    CHECK_EQ(markdown_to_plain("![cat](https://x.y/c.png)"), std::string("[image: cat]"));
    CHECK_EQ(markdown_to_plain("> quoted\n\n\n\nnext"), std::string("| quoted\n\nnext"));
    CHECK_EQ(markdown_to_plain("# Title\n* one\n* two"), std::string("Title\n- one\n- two"));
    CHECK_EQ(markdown_to_plain("snake_case_name"), std::string("snake_case_name"));
    CHECK_EQ(markdown_to_plain("Tom &amp; Jerry &lt;3"), std::string("Tom & Jerry <3"));
    CHECK_EQ(markdown_to_plain("::: spoiler Ending\nhidden\n:::"), std::string("[spoiler: Ending]\nhidden"));
    CHECK_EQ(markdown_to_plain("```\nint x;\n```"), std::string("  int x;"));
}

void test_text_helpers() {
    using namespace lemmy::text;
    const std::time_t now = 1764496800;  // 2025-11-30T10:00:00Z
    CHECK_EQ(format_age("2025-11-30T09:59:30Z", now), std::string("now"));
    CHECK_EQ(format_age("2025-11-30T09:15:00.123456Z", now), std::string("45m"));
    CHECK_EQ(format_age("2025-11-30T07:00:00Z", now), std::string("3h"));
    CHECK_EQ(format_age("2025-11-28T10:00:00Z", now), std::string("2d"));
    CHECK_EQ(format_age("2025-10-01T10:00:00Z", now), std::string("8w"));
    CHECK_EQ(format_age("2023-11-30T10:00:00Z", now), std::string("2y"));
    CHECK_EQ(format_age("garbage", now), std::string());

    CHECK_EQ(compact_number(999), std::string("999"));
    CHECK_EQ(compact_number(1234), std::string("1.2k"));
    CHECK_EQ(compact_number(25300), std::string("25k"));
    CHECK_EQ(compact_number(-1500000), std::string("-1.5M"));

    CHECK_EQ(single_line("a\n b\t\tc  "), std::string("a b c"));
    CHECK_EQ(url_domain("https://www.example.com/a?b"), std::string("example.com"));
}

void test_instance_url() {
    using lemmy::normalize_instance_url;
    CHECK_EQ(normalize_instance_url("lemmy.world"), std::string("https://lemmy.world"));
    CHECK_EQ(normalize_instance_url(" Lemmy.World/c/tech "), std::string("https://lemmy.world"));
    CHECK_EQ(normalize_instance_url("http://localhost:8536"), std::string("http://localhost:8536"));
    CHECK_EQ(normalize_instance_url("!tech@lemmy.ml"), std::string("https://lemmy.ml"));
    CHECK_EQ(normalize_instance_url("nodot"), std::string());
    CHECK_EQ(normalize_instance_url("ftp://x.y"), std::string());
    CHECK_EQ(lemmy::instance_host("https://lemmy.world"), std::string("lemmy.world"));
}

void test_sort_names() {
    CHECK_EQ(std::string(lemmy::to_string(lemmy::PostSort::TopDay)), std::string("TopDay"));
    CHECK(lemmy::post_sort_from_string("TopWeek") == lemmy::PostSort::TopWeek);
    CHECK(!lemmy::post_sort_from_string("Bogus").has_value());
    CHECK(lemmy::listing_type_from_string("Local") == lemmy::ListingType::Local);
}

} // namespace

int main() {
    test_site();
    test_post_list();
    test_post_detail();
    test_comments_and_tree();
    test_error_code();
    test_markdown();
    test_text_helpers();
    test_instance_url();
    test_sort_names();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
