/*
 * SPDX-License-Identifier: MIT
 */

#include "feed_screen.h"

#include "image.h"
#include "image_box.h"
#include "image_screen.h"
#include "instance_screen.h"
#include "login_screen.h"
#include "post_actions.h"
#include "post_composer_screen.h"
#include "post_screen.h"
#include "styles.h"
#include "community_info_screen.h"
#include "content_filter.h"
#include "inbox_screen.h"
#include "profile_screen.h"
#include "reader_screen.h"
#include "search_screen.h"
#include "settings_screen.h"
#include "subscriptions_screen.h"
#include "text.h"

#include <algorithm>
#include <functional>

namespace screen {
namespace {

constexpr int kPageSize = 20;
constexpr int kLoadMoreThreshold = 4;
constexpr int kThumbSize = 40;
// Thumbnails are requested a little larger than shown, which lets pict-rs
// share them across screens and keeps the downscale sharp.
constexpr int kThumbRequest = 96;
// With "hide read posts" on, stop fetching after this many pages in a row
// that were all read, so a fully read feed doesn't page forever.
constexpr int kMaxSkippedPages = 5;

// Thumbnail candidates, best first: Lemmy's own thumbnail, then the link
// itself when it points straight at an image.
std::vector<std::string> preview_urls(const lemmy::Post& post) {
    std::vector<std::string> urls;
    if (!post.thumbnail_url.empty()) urls.push_back(lemmy::image::sized_url(post.thumbnail_url, kThumbRequest));
    if (lemmy::image::looks_like_image_url(post.url)) urls.push_back(lemmy::image::sized_url(post.url, kThumbRequest));
    return urls;
}

// The meta line uses LVGL recoloring to highlight the user's vote.
std::string post_meta(const lemmy::Post& post, bool show_community) {
    using actions::escape_recolor;
    std::string meta;
    auto add = [&meta](const std::string& part) {
        if (part.empty()) return;
        if (!meta.empty()) meta += " · ";
        meta += part;
    };
    if (post.saved) add("★");
    if (post.featured) add("Pinned");
    if (post.nsfw) add("NSFW");
    if (post.locked) add("Locked");
    if (show_community) add(escape_recolor(post.community.handle()));
    else add(escape_recolor(post.creator.handle()));
    add(actions::score_text(post.score, post.my_vote, true));
    add(lemmy::text::compact_number(post.comments) + (post.comments == 1 ? " comment" : " comments"));
    add(lemmy::text::format_age(post.published));
    if (!post.url.empty()) add(escape_recolor(lemmy::text::url_domain(post.url)));
    return meta;
}

std::vector<lemmy::ListingType> feed_choices(bool logged_in) {
    if (logged_in) return {lemmy::ListingType::Subscribed, lemmy::ListingType::Local, lemmy::ListingType::All};
    return {lemmy::ListingType::Local, lemmy::ListingType::All};
}

} // namespace

FeedScreen::FeedScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : FeedScreen(host, view_model, assets, Kind::Main, std::nullopt) {}

FeedScreen::FeedScreen(Host& host,
                       viewmodel::BaseViewModel& view_model,
                       app::AssetManager& assets,
                       lemmy::Community community)
    : FeedScreen(host, view_model, assets, Kind::Community, std::move(community)) {}

std::unique_ptr<FeedScreen> FeedScreen::saved(Host& host,
                                              viewmodel::BaseViewModel& view_model,
                                              app::AssetManager& assets) {
    return std::unique_ptr<FeedScreen>(new FeedScreen(host, view_model, assets, Kind::Saved, std::nullopt));
}

FeedScreen::FeedScreen(Host& host,
                       viewmodel::BaseViewModel& view_model,
                       app::AssetManager& assets,
                       Kind kind,
                       std::optional<lemmy::Community> community)
    : BaseScreen(host, view_model, assets),
      kind_(kind),
      community_(std::move(community)),
      sort_(kind == Kind::Saved ? lemmy::PostSort::New : view_model.settings().post_sort) {
    if (kind_ == Kind::Community) {
        const auto& sorts = view_model.settings().community_sorts;
        if (auto it = sorts.find(community_->actor_id); it != sorts.end()) sort_ = it->second;
    }
    init();
}

std::string FeedScreen::title() const {
    auto* self = const_cast<FeedScreen*>(this);
    const std::string sort = lemmy::label(sort_);
    if (kind_ == Kind::Community) {
        std::string title = community_->handle() + " · " + sort;
        if (community_->subscribed == lemmy::SubscribedState::Subscribed) title += " · Joined";
        if (community_->subscribed == lemmy::SubscribedState::Pending) title += " · Joining";
        return title;
    }
    if (kind_ == Kind::Saved) return "Saved posts · " + sort;
    auto* client = self->host().client();
    const std::string host_name = client ? lemmy::instance_host(client->instance_url()) : "";
    return std::string(lemmy::to_string(self->view_model().settings().listing)) + " · " + sort +
           (host_name.empty() ? "" : " · " + host_name);
}

std::string FeedScreen::help_badge() const {
    switch (kind_) {
        case Kind::Community: return "COMMUNITY";
        case Kind::Saved: return "SAVED";
        default: return "FEED";
    }
}

std::vector<view::widgets::HelpRow> FeedScreen::help_rows() const {
    std::vector<view::widgets::HelpRow> rows = {
        {"f x  Space b", "Move, page down / up"},
        {"Enter / c", "Open post"},
        {"u  d", "Upvote / downvote"},
        {"s  Del  n", "Save / hide / new post"},
        {"p  /", "View post's image / search"},
        {"l", "Open the post's link in reader view"},
    };
    switch (kind_) {
        case Kind::Main:
            rows.push_back({"o  v", "Sort / feed"});
            rows.push_back({"h", "Open the post's community"});
            rows.push_back({"i", "Inbox (logged in) / switch instance"});
            rows.push_back({"a", "Account: inbox, profile, settings, switch"});
            break;
        case Kind::Community:
            rows.push_back({"o", "Sort"});
            rows.push_back({"m  h", "Join / leave, community info"});
            rows.push_back({"i", "Inbox"});
            rows.push_back({"Esc / z", "Back"});
            break;
        case Kind::Saved:
            rows.push_back({"o", "Sort"});
            rows.push_back({"Esc / z", "Back"});
            break;
    }
    rows.push_back({"g  t", "Refresh / light-dark"});
    return rows;
}

std::string FeedScreen::footer() const {
    const bool logged_in = const_cast<FeedScreen*>(this)->host().logged_in();
    switch (kind_) {
        case Kind::Community:
            return logged_in ? "f/x move  c open  m join  h about  z back  ? keys"
                             : "f/x move  c open  h about  z back  ? keys";
        case Kind::Saved:
            return "f/x move  c open  s unsave  z back  ? keys";
        default:
            return logged_in ? "f/x move  c open  u/d vote  i inbox  a account  ? keys"
                             : "f/x move  c open  v feed  a log in  ? keys";
    }
}

void FeedScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectableList>(content);
    list_->set_on_selection_changed([this](int) { maybe_load_more(); });
    set_footer(footer());
    reload();
}

void FeedScreen::reload() {
    ++generation_;
    list_->clear();
    posts_.clear();
    rows_.clear();
    loading_item_ = nullptr;
    next_page_.clear();
    end_reached_ = false;
    loading_ = false;
    skipped_read_ = 0;
    filter_signature_ = current_filter_signature();
    refresh_title();
    set_footer(footer());
    set_status("Loading...");
    load_more();
}

void FeedScreen::load_more() {
    auto* client = host().client();
    if (!client || loading_ || end_reached_) return;
    loading_ = true;
    const bool first_page = posts_.empty();

    if (!first_page && !loading_item_) {
        auto& styles = view::Styles::get();
        loading_item_ = list_->add_item();
        auto* label = lv_label_create(loading_item_);
        lv_label_set_text(label, "Loading more...");
        lv_obj_add_style(label, styles.muted(), 0);
        lv_obj_set_style_text_font(label, styles.fonts().meta, 0);
    }

    lemmy::PostQuery query;
    query.type = view_model().settings().listing;
    query.sort = sort_;
    if (community_) query.community_id = community_->id;
    query.saved_only = kind_ == Kind::Saved;
    if (kind_ == Kind::Saved) query.type = lemmy::ListingType::All;
    query.page_cursor = next_page_;
    query.limit = kPageSize;

    const auto generation = generation_;
    client->list_posts(query, guarded([this, generation, first_page](lemmy::Result<lemmy::PostPage> result) {
        if (generation != generation_) return;
        on_page(std::move(result), first_page);
    }));
}

void FeedScreen::on_page(lemmy::Result<lemmy::PostPage> result, bool first_page) {
    loading_ = false;
    auto drop_loading_item = [this] {
        if (!loading_item_) return;
        const int index = static_cast<int>(list_->count()) - 1;
        if (index >= 0 && list_->item(static_cast<size_t>(index)) == loading_item_) {
            list_->remove(static_cast<size_t>(index));
        }
        loading_item_ = nullptr;
    };

    if (auto* error = std::get_if<lemmy::Error>(&result)) {
        drop_loading_item();
        if (posts_.empty()) {
            std::string hint = "Press g to retry.";
            if (error->code == "not_logged_in") hint = "Press a to log in, or v for another feed.";
            set_status("Couldn't load posts.\n" + error->message + "\n" + hint, true);
        } else {
            host().toast("Couldn't load more: " + error->message, ToastKind::Error);
        }
        return;
    }

    auto& page = std::get<lemmy::PostPage>(result);
    next_page_ = page.next_page;
    end_reached_ = page.posts.empty() || next_page_.empty();

    // Keep the loading row at the end while new rows are added before it.
    drop_loading_item();
    const bool hide_read = kind_ == Kind::Main && host().logged_in() && view_model().settings().hide_read;
    const auto& settings = view_model().settings();
    const lemmy::ContentFilter filter = kind_ == Kind::Saved
                                            ? lemmy::ContentFilter()
                                            : lemmy::ContentFilter(settings.filter_keywords, settings.filter_sites,
                                                                   settings.nsfw == model::NsfwMode::Hide);
    const bool skipping = hide_read || !filter.empty();
    size_t added = 0;
    for (auto& post : page.posts) {
        // Lemmy can repeat a post across pages when scores change; skip those.
        const bool seen = std::any_of(posts_.begin(), posts_.end(),
                                      [&post](const lemmy::Post& p) { return p.id == post.id; });
        if (seen) continue;
        if (hide_read && post.read) continue;
        if (filter.hides(post)) continue;
        append_post_item(post);
        posts_.push_back(std::move(post));
        ++added;
    }

    // A page of only read posts: fetch on, but not forever.
    if (skipping && added == 0 && !end_reached_) {
        if (++skipped_read_ < kMaxSkippedPages) {
            load_more();
            return;
        }
        end_reached_ = true;
    } else {
        skipped_read_ = 0;
    }

    if (posts_.empty()) {
        if (kind_ == Kind::Saved) set_status("Nothing saved yet.\nPress s on a post to save it.");
        else if (kind_ == Kind::Community) set_status("No posts in this community yet.");
        else if (hide_read) set_status("You've read everything here.\nPress a to show read posts.");
        else if (!filter.empty()) set_status("Everything here was filtered out.\nSee Settings in the account menu (a).");
        else if (view_model().settings().listing == lemmy::ListingType::Subscribed)
            set_status("No posts from your communities yet.\nPress v for Local or All.");
        else set_status("No posts here yet.");
        return;
    }
    set_status("");
    if (first_page) list_->select(0);
    if (end_reached_ && !first_page && added == 0) host().toast("That's everything", ToastKind::Info);
}

void FeedScreen::append_post_item(const lemmy::Post& post) {
    auto& styles = view::Styles::get();
    auto* item = list_->add_item();
    lv_obj_t* text_column = item;

    const auto thumbnail_urls = preview_urls(post);
    if (!thumbnail_urls.empty()) {
        lv_obj_set_flex_flow(item, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(item, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(item, 5, 0);

        auto* thumb = view::widgets::image_box_create(item, kThumbSize, kThumbSize);
        if (post.nsfw && view_model().settings().nsfw != model::NsfwMode::Show) {
            view::widgets::image_box_set_message(thumb, "NSFW");
        } else {
            view::widgets::image_box_load(thumb, host().images(), thumbnail_urls,
                                          {lemmy::image::Fit::Cover, false, false});
        }

        text_column = lv_obj_create(item);
        lv_obj_remove_style_all(text_column);
        lv_obj_set_height(text_column, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(text_column, 1);
        lv_obj_set_flex_flow(text_column, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(text_column, 1, 0);
        lv_obj_clear_flag(text_column, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(text_column, LV_OBJ_FLAG_CLICKABLE);
    }

    Row row;
    row.title = lv_label_create(text_column);
    lv_label_set_text(row.title, lemmy::text::single_line(lemmy::text::markdown_to_plain(post.name)).c_str());
    lv_obj_set_width(row.title, LV_PCT(100));
    lv_label_set_long_mode(row.title, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(row.title, styles.fonts().item, 0);
    lv_obj_set_style_max_height(row.title, lv_font_get_line_height(styles.fonts().item) * 2 + 2, 0);
    lv_obj_add_style(row.title, styles.text(), 0);

    row.meta = lv_label_create(text_column);
    lv_label_set_recolor(row.meta, true);
    lv_obj_set_width(row.meta, LV_PCT(100));
    lv_label_set_long_mode(row.meta, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(row.meta, styles.fonts().meta, 0);
    lv_obj_add_style(row.meta, styles.muted(), 0);
    lv_obj_set_height(row.meta, lv_font_get_line_height(styles.fonts().meta));
    rows_.push_back(row);

    // update_row() refreshes these when the post changes (votes, read).
    lv_label_set_text(row.meta, post_meta(post, kind_ != Kind::Community).c_str());
    if (post.read) lv_obj_add_style(row.title, styles.muted(), 0);
}

void FeedScreen::update_row(size_t index) {
    if (index >= rows_.size() || index >= posts_.size()) return;
    auto& styles = view::Styles::get();
    const auto& post = posts_[index];
    const auto& row = rows_[index];
    lv_label_set_text(row.meta, post_meta(post, kind_ != Kind::Community).c_str());
    lv_obj_remove_style(row.title, styles.muted(), 0);
    if (post.read) lv_obj_add_style(row.title, styles.muted(), 0);
}

void FeedScreen::apply_post(const lemmy::Post& post) {
    for (size_t i = 0; i < posts_.size(); ++i) {
        if (posts_[i].id != post.id) continue;
        if (post.deleted) {
            list_->remove(i);
            posts_.erase(posts_.begin() + static_cast<long>(i));
            rows_.erase(rows_.begin() + static_cast<long>(i));
            return;
        }
        // Responses to writes can lack fields the list had; keep the read mark.
        const bool read = posts_[i].read || post.read;
        posts_[i] = post;
        posts_[i].read = read;
        update_row(i);
        return;
    }
}

int FeedScreen::selected_index() const {
    const int index = list_->selected();
    return index >= 0 && index < static_cast<int>(posts_.size()) ? index : -1;
}

void FeedScreen::maybe_load_more() {
    if (loading_ || end_reached_) return;
    if (list_->selected() >= static_cast<int>(posts_.size()) - kLoadMoreThreshold) load_more();
}

void FeedScreen::open_selected() {
    const int index = selected_index();
    if (index < 0) return;
    auto& post = posts_[static_cast<size_t>(index)];
    if (host().logged_in() && !post.read && host().client()) {
        post.read = true;
        update_row(static_cast<size_t>(index));
        host().client()->mark_post_read(post.id, true, [](lemmy::Result<bool>) {});
    }
    host().push(std::make_unique<PostScreen>(host(), view_model(), assets(), post,
                                             guarded([this](const lemmy::Post& changed) { apply_post(changed); })));
}

void FeedScreen::open_selected_image() {
    const int index = selected_index();
    if (index < 0) return;
    auto viewer = ImageScreen::for_post(host(), view_model(), assets(), posts_[static_cast<size_t>(index)]);
    if (viewer) {
        host().push(std::move(viewer));
    } else {
        host().toast("This post has no image", ToastKind::Info);
    }
}

void FeedScreen::open_selected_link() {
    const int index = selected_index();
    if (index < 0) return;
    const auto& post = posts_[static_cast<size_t>(index)];
    open_reader_for(host(), view_model(), assets(), picker_, post_links(post.url, post.body));
}

void FeedScreen::open_selected_community() {
    const int index = selected_index();
    if (index < 0) return;
    host().push(std::make_unique<FeedScreen>(host(), view_model(), assets(),
                                             posts_[static_cast<size_t>(index)].community));
}

void FeedScreen::vote_selected(int direction) {
    const int index = selected_index();
    if (index < 0) return;
    actions::vote_post(host(), posts_[static_cast<size_t>(index)], direction,
                       guarded([this](const lemmy::Post& post) { apply_post(post); }));
}

void FeedScreen::save_selected() {
    const int index = selected_index();
    if (index < 0) return;
    actions::toggle_save_post(host(), posts_[static_cast<size_t>(index)],
                              guarded([this](const lemmy::Post& post) { apply_post(post); }));
}

void FeedScreen::hide_selected() {
    if (!actions::require_login(host(), "hide posts")) return;
    const int index = selected_index();
    if (index < 0 || !host().client()) return;
    if (!host().site().version_at_least(0, 19, 4)) {
        host().toast("Hiding posts needs Lemmy 0.19.4 or newer", ToastKind::Warning);
        return;
    }
    const auto post = posts_[static_cast<size_t>(index)];
    list_->remove(static_cast<size_t>(index));
    posts_.erase(posts_.begin() + index);
    rows_.erase(rows_.begin() + index);
    if (!posts_.empty()) list_->select(std::min(index, static_cast<int>(posts_.size()) - 1));
    host().client()->hide_post(post.id, true, [&h = host()](lemmy::Result<bool> result) {
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            h.toast("Couldn't hide: " + error->message, ToastKind::Error);
        }
    });
    host().toast("Post hidden", ToastKind::Info);
    if (posts_.empty() && end_reached_) set_status("No posts here.");
    maybe_load_more();
}

void FeedScreen::toggle_subscription() {
    if (kind_ != Kind::Community || subscribing_) return;
    if (!actions::require_login(host(), "join communities") || !host().client()) return;
    const bool follow = community_->subscribed == lemmy::SubscribedState::NotSubscribed;
    subscribing_ = true;
    host().client()->follow_community(
        community_->id, follow, guarded([this, follow](lemmy::Result<lemmy::Community> result) {
            subscribing_ = false;
            if (auto* error = std::get_if<lemmy::Error>(&result)) {
                host().toast("Couldn't " + std::string(follow ? "join: " : "leave: ") + error->message,
                             ToastKind::Error);
                return;
            }
            community_->subscribed = std::get<lemmy::Community>(result).subscribed;
            refresh_title();
            const auto name = community_->handle();
            if (community_->subscribed == lemmy::SubscribedState::Pending) {
                host().toast("Join request sent to " + name, ToastKind::Info);
            } else {
                host().toast((follow ? "Joined " : "Left ") + name, ToastKind::Success);
            }
        }));
}

void FeedScreen::new_post() {
    if (kind_ == Kind::Saved) return;
    if (!actions::require_login(host(), "post")) return;
    host().push(std::make_unique<PostComposerScreen>(
        host(), view_model(), assets(), community_, guarded([this](const lemmy::Post& post) {
            // Refresh the feed behind it and open the new post.
            reload();
            host().push(std::make_unique<PostScreen>(host(), view_model(), assets(), post,
                                                     guarded([this](const lemmy::Post& p) { apply_post(p); })));
        })));
}

void FeedScreen::open_account_menu() {
    std::vector<std::string> options;
    std::vector<std::function<void()>> actions;
    auto add = [&options, &actions](std::string label, std::function<void()> action) {
        options.push_back(std::move(label));
        actions.push_back(std::move(action));
    };
    if (host().logged_in()) {
        const int unread = view_model().unread();
        add(unread > 0 ? "Inbox (" + std::to_string(unread) + " unread)" : std::string("Inbox"), [this] {
            host().push(std::make_unique<InboxScreen>(host(), view_model(), assets()));
        });
        add("My profile", [this] {
            host().push(std::make_unique<ProfileScreen>(host(), view_model(), assets(), host().site().me));
        });
        add("Subscriptions", [this] {
            host().push(std::make_unique<SubscriptionsScreen>(host(), view_model(), assets()));
        });
        add("Saved posts", [this] { host().push(FeedScreen::saved(host(), view_model(), assets())); });
        add("Settings", [this] { host().push(std::make_unique<SettingsScreen>(host(), view_model(), assets())); });
        add("Switch account", [this] { open_account_switcher(); });
        add("Log out " + host().site().me.name, [this] { host().logout(); });
    } else {
        add("Log in", [this] { host().push(std::make_unique<LoginScreen>(host(), view_model(), assets())); });
        for (const auto& account : host().accounts()) {
            add("Use " + account.username + "@" + lemmy::instance_host(account.instance_url),
                [this, account] { host().switch_account(account); });
        }
        add("Switch instance", [this] {
            host().push(std::make_unique<InstanceScreen>(host(), view_model(), assets()));
        });
        add("Settings", [this] { host().push(std::make_unique<SettingsScreen>(host(), view_model(), assets())); });
    }
    picker_.open(host().logged_in() ? "Account" : "Not logged in", options, 0, [actions](int choice) {
        if (choice >= 0 && choice < static_cast<int>(actions.size())) actions[static_cast<size_t>(choice)]();
    });
}

void FeedScreen::open_account_switcher() {
    std::vector<std::string> options;
    std::vector<std::function<void()>> actions;
    int current = 0;
    for (const auto& account : host().accounts()) {
        if (account.active) current = static_cast<int>(options.size());
        options.push_back((account.active ? "✓ " : "") + account.username + "@" +
                          lemmy::instance_host(account.instance_url));
        actions.push_back([this, account] {
            if (!account.active) host().switch_account(account);
        });
    }
    options.push_back("+ Add account here");
    actions.push_back([this] { host().push(std::make_unique<LoginScreen>(host(), view_model(), assets())); });
    options.push_back("+ Other instance");
    actions.push_back([this] { host().push(std::make_unique<InstanceScreen>(host(), view_model(), assets())); });
    picker_.open("Switch account", options, current, [actions](int choice) {
        if (choice >= 0 && choice < static_cast<int>(actions.size())) actions[static_cast<size_t>(choice)]();
    });
}

void FeedScreen::on_shown() {
    // Settings changed elsewhere (filters, NSFW, read posts): reload.
    if (!filter_signature_.empty() && filter_signature_ != current_filter_signature()) reload();
}

std::string FeedScreen::current_filter_signature() {
    const auto& settings = view_model().settings();
    std::string signature = std::to_string(settings.hide_read) + model::to_string(settings.nsfw);
    for (const auto& keyword : settings.filter_keywords) signature += "|k" + keyword;
    for (const auto& site : settings.filter_sites) signature += "|s" + site;
    const auto& blocks = host().site();
    signature += "|b" + std::to_string(blocks.blocked_people.size()) + "," +
                 std::to_string(blocks.blocked_communities.size()) + "," +
                 std::to_string(blocks.blocked_instances.size());
    return signature;
}

void FeedScreen::pick_feed() {
    const auto choices = feed_choices(host().logged_in());
    std::vector<std::string> options;
    int current = 0;
    for (size_t i = 0; i < choices.size(); ++i) {
        options.emplace_back(lemmy::to_string(choices[i]));
        if (choices[i] == view_model().settings().listing) current = static_cast<int>(i);
    }
    picker_.open("Feed", options, current, [this, choices](int choice) {
        view_model().settings().listing = choices[static_cast<size_t>(choice)];
        host().save_settings();
        reload();
    });
}

void FeedScreen::pick_sort() {
    std::vector<std::string> options;
    int current = 0;
    const auto& sorts = lemmy::post_sorts();
    for (size_t i = 0; i < sorts.size(); ++i) {
        options.emplace_back(lemmy::label(sorts[i]));
        if (sorts[i] == sort_) current = static_cast<int>(i);
    }
    picker_.open("Sort posts", options, current, [this](int choice) {
        sort_ = lemmy::post_sorts()[static_cast<size_t>(choice)];
        if (kind_ == Kind::Main) {
            view_model().settings().post_sort = sort_;
            host().save_settings();
        } else if (kind_ == Kind::Community) {
            // Remembered for this community.
            view_model().settings().community_sorts[community_->actor_id] = sort_;
            host().save_settings();
        }
        reload();
    });
}

bool FeedScreen::handle_key(uint32_t key) {
    if (picker_.is_open()) return picker_.handle_key(key);

    switch (key) {
        case 'j':
        case LV_KEY_DOWN:
            list_->move(1);
            return true;
        case 'k':
        case LV_KEY_UP:
            list_->move(-1);
            return true;
        case ' ':
        case LV_KEY_NEXT:
            list_->page(1);
            maybe_load_more();
            return true;
        case 'b':
        case LV_KEY_PREV:
            list_->page(-1);
            return true;
        case LV_KEY_ENTER:
        case LV_KEY_RIGHT:
            open_selected();
            return true;
        case 'u':
            vote_selected(1);
            return true;
        case 'd':
            vote_selected(-1);
            return true;
        case 's':
            save_selected();
            return true;
        case LV_KEY_BACKSPACE:
        case LV_KEY_DEL:
            hide_selected();
            return true;
        case 'o':
            pick_sort();
            return true;
        case 'p':
            open_selected_image();
            return true;
        case 'l':
            open_selected_link();
            return true;
        case 'a':
            open_account_menu();
            return true;
        case 'n':
            new_post();
            return true;
        case 'g':
        case LV_KEY_HOME:
            reload();
            return true;
        case LV_KEY_END:
            if (!posts_.empty()) list_->select(static_cast<int>(posts_.size()) - 1);
            return true;
        case 't':
            view_model().toggle_dark_mode();
            return true;
        default:
            break;
    }

    if (kind_ == Kind::Community && key == 'm') {
        toggle_subscription();
        return true;
    }
    if (kind_ == Kind::Community && key == 'h') {
        host().push(std::make_unique<CommunityInfoScreen>(host(), view_model(), assets(), *community_));
        return true;
    }
    if (key == '/') {
        host().push(std::make_unique<SearchScreen>(host(), view_model(), assets(),
                                                   kind_ == Kind::Community ? community_ : std::nullopt));
        return true;
    }
    if (key == 'i' && host().logged_in()) {
        host().push(std::make_unique<InboxScreen>(host(), view_model(), assets()));
        return true;
    }
    if (kind_ == Kind::Main) {
        switch (key) {
            case 'v':
                pick_feed();
                return true;
            case 'h':
                open_selected_community();
                return true;
            case 'i':
                host().push(std::make_unique<InstanceScreen>(host(), view_model(), assets()));
                return true;
            default:
                break;
        }
    }
    return false;
}

} // namespace screen
