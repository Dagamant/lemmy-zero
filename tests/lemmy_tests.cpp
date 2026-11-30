/*
 * SPDX-License-Identifier: MIT
 *
 * Host unit tests for the Lemmy client's parsing and text helpers.
 * Run: ./build/linux-x86-64/Debug/lemmy_tests  (or ctest)
 */

#include "client.h"
#include "comment_tree.h"
#include "content_filter.h"
#include "parse.h"
#include "image.h"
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

void test_images() {
    using lemmy::image::Fit;
    std::string error;

    // 64x32: left half red, right half blue.
    auto jpg = lemmy::image::decode(fixture("sample.jpg"), 400, 400, Fit::Contain, error);
    CHECK(error.empty());
    CHECK_EQ(jpg.width, 64);  // never enlarged
    CHECK_EQ(jpg.height, 32);
    const uint32_t left = jpg.pixels[16 * 64 + 8];
    const uint32_t right = jpg.pixels[16 * 64 + 56];
    CHECK((left >> 24) == 0xFF);
    CHECK(((left >> 16) & 0xFF) > 200 && (left & 0xFF) < 60);    // red
    CHECK(((right >> 16) & 0xFF) < 60 && (right & 0xFF) > 200);  // blue

    auto half = lemmy::image::decode(fixture("sample.jpg"), 32, 32, Fit::Contain, error);
    CHECK_EQ(half.width, 32);
    CHECK_EQ(half.height, 16);
    auto cover = lemmy::image::decode(fixture("sample.jpg"), 16, 16, Fit::Cover, error);
    CHECK_EQ(cover.width, 16);
    CHECK_EQ(cover.height, 16);

    auto wide = lemmy::image::decode(fixture("sample.jpg"), 320, 1000, Fit::Width, error);
    CHECK_EQ(wide.width, 256);  // enlarged, but at most 4x
    CHECK_EQ(wide.height, 128);
    auto wide2 = lemmy::image::decode(fixture("sample.jpg"), 100, 1000, Fit::Width, error);
    CHECK_EQ(wide2.width, 100);
    CHECK_EQ(wide2.height, 50);
    auto capped = lemmy::image::decode(fixture("sample.jpg"), 320, 40, Fit::Width, error);
    CHECK_EQ(capped.width, 80);  // limited by the height
    CHECK_EQ(capped.height, 40);

    // 10x20 PNG: top half opaque green, bottom half transparent.
    auto png = lemmy::image::decode(fixture("sample.png"), 100, 100, Fit::Contain, error);
    CHECK(error.empty());
    CHECK_EQ(png.width, 10);
    CHECK_EQ(png.height, 20);
    CHECK_EQ(png.pixels[2 * 10 + 5], 0xFF00FF00u);
    CHECK_EQ(png.pixels[15 * 10 + 5] >> 24, 0u);

    auto bad = lemmy::image::decode("<html>nope</html>", 50, 50, Fit::Contain, error);
    CHECK(bad.empty());
    CHECK(!error.empty());
    error.clear();
    auto webp = lemmy::image::decode(std::string("RIFF\0\0\0\0WEBPVP8 ", 16), 50, 50, Fit::Contain, error);
    CHECK(webp.empty());
    CHECK(error.find("WebP") != std::string::npos);

    CHECK(lemmy::image::looks_like_image_url("https://lemmy.world/pictrs/image/abc.jpeg"));
    CHECK(lemmy::image::looks_like_image_url("https://i.imgur.com/x.PNG?raw=1"));
    CHECK(!lemmy::image::looks_like_image_url("https://example.com/article"));
    CHECK_EQ(lemmy::image::sized_url("https://lemmy.world/pictrs/image/abc.webp?x=1", 96),
             std::string("https://lemmy.world/pictrs/image/abc.webp?format=jpg&thumbnail=96"));
    CHECK_EQ(lemmy::image::sized_url("https://i.imgur.com/x.jpg", 96), std::string("https://i.imgur.com/x.jpg"));
}

void test_inbox_parsing() {
    const auto replies = lemmy::parse::replies(R"({"replies":[{"comment_reply":{"id":3,"read":false,
        "published":"2026-01-01T00:00:00Z"},"comment":{"id":9,"post_id":5,"path":"0.4.9","content":"hi"},
        "creator":{"id":2,"name":"ada"},"post":{"id":5,"name":"Post title"},
        "community":{"id":1,"name":"linux"},"recipient":{"id":7,"name":"demo"},"counts":{"score":2}}]})");
    CHECK_EQ(replies.size(), size_t{1});
    CHECK(replies[0].kind == lemmy::InboxKind::Reply);
    CHECK_EQ(replies[0].id, int64_t{3});
    CHECK(!replies[0].read);
    CHECK_EQ(replies[0].creator.name, std::string("ada"));
    CHECK_EQ(replies[0].comment.post_name, std::string("Post title"));
    CHECK_EQ(replies[0].comment.community.name, std::string("linux"));
    CHECK_EQ(replies[0].comment.root_id(), int64_t{4});

    const auto mentions = lemmy::parse::mentions(R"({"mentions":[{"person_mention":{"id":8,"read":true},
        "comment":{"id":10,"path":"0.10","published":"2026-01-02T00:00:00Z"},"creator":{"id":3,"name":"kat"}}]})");
    CHECK(mentions[0].kind == lemmy::InboxKind::Mention);
    CHECK(mentions[0].read);
    CHECK_EQ(mentions[0].published, std::string("2026-01-02T00:00:00Z"));
    CHECK_EQ(mentions[0].comment.root_id(), int64_t{10});

    const auto pms = lemmy::parse::private_messages(R"({"private_messages":[{"private_message":{"id":4,
        "content":"hello","read":false,"deleted":false,"published":"2026-01-03T00:00:00Z"},
        "creator":{"id":2,"name":"ada"},"recipient":{"id":7,"name":"demo"}}]})");
    CHECK(pms[0].kind == lemmy::InboxKind::Message);
    CHECK_EQ(pms[0].content, std::string("hello"));
    CHECK_EQ(pms[0].recipient.id, int64_t{7});

    const auto counts = lemmy::parse::unread_counts(R"({"replies":2,"mentions":1,"private_messages":3})");
    CHECK_EQ(counts.total(), int64_t{6});

    const auto person = lemmy::parse::person_details(R"({"person_view":{"person":{"id":2,"name":"ada",
        "bio":"Hi there","published":"2020-01-01T00:00:00Z"},"counts":{"post_count":4,"comment_count":12}},
        "posts":[{"post":{"id":1,"name":"P"},"creator":{"id":2,"name":"ada"},"community":{"id":1,"name":"c"},"counts":{}}],
        "comments":[{"comment":{"id":5,"path":"0.5"},"creator":{"id":2,"name":"ada"},"post":{"id":1,"name":"P"},"counts":{}}],
        "moderates":[{"community":{"id":1,"name":"c"},"moderator":{"id":2,"name":"ada"}}]})");
    CHECK_EQ(person.person.name, std::string("ada"));
    CHECK_EQ(person.bio, std::string("Hi there"));
    CHECK_EQ(person.comment_count, int64_t{12});
    CHECK_EQ(person.posts.size(), size_t{1});
    CHECK_EQ(person.comments[0].post_name, std::string("P"));
    CHECK_EQ(person.moderates[0].name, std::string("c"));

    const auto community = lemmy::parse::community_details(R"({"community_view":{"community":{"id":1,"name":"c",
        "description":"About"},"subscribed":"Subscribed","counts":{"subscribers":50,"posts":7,"comments":30,
        "users_active_month":9}},"moderators":[{"community":{"id":1},"moderator":{"id":2,"name":"ada"}}]})");
    CHECK_EQ(community.community.subscribers, int64_t{50});
    CHECK(community.community.subscribed == lemmy::SubscribedState::Subscribed);
    CHECK_EQ(community.users_active_month, int64_t{9});
    CHECK_EQ(community.moderators.size(), size_t{1});
}

void test_content_filter() {
    lemmy::ContentFilter filter({"Crypto", "  "}, {"example.com", "https://Spam.net/x"}, false);
    lemmy::Post post;
    post.name = "A normal title";
    CHECK(!filter.hides(post));
    post.body = "talking about CRYPTO coins";
    CHECK(filter.hides(post));
    post.body.clear();
    post.url = "https://www.example.com/article";
    CHECK(filter.hides(post));
    post.url = "https://notexample.com/article";
    CHECK(!filter.hides(post));
    post.url = "http://spam.net:8080/";
    CHECK(filter.hides(post));
    post.url.clear();
    post.nsfw = true;
    CHECK(!filter.hides(post));
    CHECK(lemmy::ContentFilter({}, {}, true).hides(post));
    CHECK(lemmy::ContentFilter().empty());
    CHECK_EQ(lemmy::ContentFilter::host_of("https://user@Lemmy.World:443/c/x"), std::string("lemmy.world"));
}

void test_upload_parsing() {
    const auto up = lemmy::parse::upload(R"({"msg":"ok","files":[{"file":"abc.jpeg","delete_token":"t1"}]})",
                                         "https://lemmy.example/");
    CHECK_EQ(up.url, std::string("https://lemmy.example/pictrs/image/abc.jpeg"));
    CHECK_EQ(up.delete_token, std::string("t1"));
    bool threw = false;
    try {
        lemmy::parse::upload(R"({"msg":"too_large","files":[]})", "https://lemmy.example");
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);
}

void test_account_parsing() {
    const auto site = lemmy::parse::site(R"({"version":"0.19.3","site_view":{"site":{"name":"S"},
        "local_site":{"enable_downvotes":false}},
        "my_user":{"local_user_view":{"person":{"id":7,"name":"demo","local":true}},
        "follows":[{"community":{"id":3,"name":"linux","actor_id":"https://x.example/c/linux"}}]}})");
    CHECK(site.logged_in);
    CHECK_EQ(site.me.name, std::string("demo"));
    CHECK_EQ(site.follows.size(), size_t{1});
    CHECK(site.follows[0].subscribed == lemmy::SubscribedState::Subscribed);
    CHECK(!site.downvotes_enabled);
    CHECK(site.version_at_least(0, 19, 3));
    CHECK(!site.version_at_least(0, 19, 4));
    CHECK(site.version_at_least(0, 18, 9));
    lemmy::Site unknown;
    CHECK(unknown.version_at_least(0, 19, 4));

    const auto login = lemmy::parse::login(R"({"jwt":"abc","registration_created":false,"verify_email_sent":false})");
    CHECK_EQ(login.jwt, std::string("abc"));
    const auto pending = lemmy::parse::login(R"({"jwt":null,"registration_created":true})");
    CHECK(pending.jwt.empty());
    CHECK(pending.registration_created);

    const auto post = lemmy::parse::post_response(R"({"post_view":{"post":{"id":5,"name":"T"},
        "creator":{"id":1,"name":"a"},"community":{"id":2,"name":"c"},
        "counts":{"score":10,"upvotes":11,"downvotes":1},"my_vote":1,"saved":true}})");
    CHECK_EQ(post.id, int64_t{5});
    CHECK_EQ(post.my_vote, 1);
    CHECK(post.saved);
    CHECK_EQ(post.score, int64_t{10});

    const auto comment = lemmy::parse::comment_response(R"({"comment_view":{"comment":{"id":9,"path":"0.9"},
        "creator":{"id":1,"name":"a"},"counts":{"score":-2},"my_vote":-1,"saved":false}})");
    CHECK_EQ(comment.id, int64_t{9});
    CHECK_EQ(comment.my_vote, -1);

    const auto community = lemmy::parse::community_response(R"({"community_view":{"community":{"id":4,"name":"x"},
        "subscribed":"Pending","counts":{"subscribers":12}}})");
    CHECK(community.subscribed == lemmy::SubscribedState::Pending);
    CHECK_EQ(community.subscribers, int64_t{12});

    const auto list = lemmy::parse::community_list(R"({"communities":[
        {"community":{"id":1,"name":"a"},"subscribed":"Subscribed","counts":{"subscribers":3}},
        {"community":{"id":2,"name":"b"},"subscribed":"NotSubscribed","counts":{}}]})");
    CHECK_EQ(list.size(), size_t{2});
    CHECK(list[0].subscribed == lemmy::SubscribedState::Subscribed);
    CHECK(list[1].subscribed == lemmy::SubscribedState::NotSubscribed);
}

void test_comment_tree_update() {
    lemmy::CommentTree tree;
    lemmy::Comment a;
    a.id = 1;
    a.path = "0.1";
    a.score = 3;
    tree.add({a});
    lemmy::Comment changed = a;
    changed.score = 4;
    changed.my_vote = 1;
    changed.path = "";  // responses keep the tree's path
    CHECK(tree.update(changed));
    CHECK_EQ(tree.find(1)->score, int64_t{4});
    CHECK_EQ(tree.find(1)->path, std::string("0.1"));
    lemmy::Comment missing;
    missing.id = 99;
    CHECK(!tree.update(missing));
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
    test_images();
    test_account_parsing();
    test_upload_parsing();
    test_content_filter();
    test_inbox_parsing();
    test_comment_tree_update();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
