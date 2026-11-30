/*
 * SPDX-License-Identifier: MIT
 */

#include "conversation_screen.h"

#include "list_labels.h"
#include "profile_screen.h"
#include "styles.h"
#include "text.h"
#include "text_composer_screen.h"

#include <algorithm>

namespace screen {
namespace {

// Lemmy has no per-person message query, so recent pages are scanned.
constexpr int kPageSize = 50;
constexpr int kMaxPages = 4;

} // namespace

ConversationScreen::ConversationScreen(Host& host, viewmodel::BaseViewModel& view_model,
                                       app::AssetManager& assets, lemmy::Person other)
    : BaseScreen(host, view_model, assets), other_(std::move(other)) {
    init();
}

std::string ConversationScreen::title() const {
    return "Messages · " + other_.handle();
}

std::vector<view::widgets::HelpRow> ConversationScreen::help_rows() const {
    return {
        {"f x  Space b", "Move, page down / up"},
        {"r / Enter", "Write a message"},
        {"p", "Profile"},
        {"g  t", "Refresh / light-dark"},
        {"Esc / z", "Back"},
    };
}

void ConversationScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectableList>(content);
    set_footer("f/x move  r write  p profile  z back  ? keys");
    reload();
}

void ConversationScreen::reload() {
    ++generation_;
    messages_.clear();
    list_->clear();
    set_status("Loading...");
    loading_ = true;
    load_page(1);
}

void ConversationScreen::load_page(int page) {
    auto* client = host().client();
    if (!client) return;
    const auto generation = generation_;
    client->list_private_messages(page, kPageSize, false,
                                  guarded([this, page, generation](lemmy::Result<std::vector<lemmy::InboxItem>> result) {
        if (generation != generation_) return;
        if (auto* error = std::get_if<lemmy::Error>(&result)) {
            loading_ = false;
            if (messages_.empty()) {
                set_status("Couldn't load messages.\n" + error->message + "\nPress g to retry.", true);
            } else {
                show();
            }
            return;
        }
        auto& batch = std::get<std::vector<lemmy::InboxItem>>(result);
        const size_t received = batch.size();
        for (auto& message : batch) {
            if (message.creator.id == other_.id || message.recipient.id == other_.id) {
                messages_.push_back(std::move(message));
            }
        }
        if (received >= static_cast<size_t>(kPageSize) && page < kMaxPages) {
            load_page(page + 1);
            return;
        }
        loading_ = false;
        show();
        mark_received_read();
    }));
}

void ConversationScreen::show() {
    std::stable_sort(messages_.begin(), messages_.end(), [](const lemmy::InboxItem& a, const lemmy::InboxItem& b) {
        return a.published < b.published;
    });
    auto& styles = view::Styles::get();
    list_->clear();
    for (const auto& message : messages_) {
        auto* item = list_->add_item();
        lv_obj_set_style_pad_row(item, 1, 0);
        const bool mine = message.creator.id != other_.id;
        std::string header = mine ? "You" : message.creator.handle();
        header += " · " + lemmy::text::format_age(message.published);
        labels::add(item, header, styles.fonts().meta_bold, mine ? styles.accent() : styles.muted(), false);
        labels::add(item, message.deleted ? "[deleted]" : lemmy::text::markdown_to_plain(message.content),
                    styles.fonts().body, message.deleted ? styles.muted() : styles.text());
    }
    if (messages_.empty()) {
        set_status("No messages with " + other_.handle() + " yet.\nPress r to write one.");
        return;
    }
    set_status("");
    list_->select(static_cast<int>(list_->count()) - 1);
}

void ConversationScreen::mark_received_read() {
    auto* client = host().client();
    if (!client) return;
    for (auto& message : messages_) {
        if (message.read || message.creator.id != other_.id) continue;
        message.read = true;
        host().adjust_unread(-1);
        client->mark_inbox_read(message, true, [](lemmy::Result<bool>) {});
    }
}

void ConversationScreen::write() {
    TextComposerScreen::Options options;
    options.title = "Message " + other_.handle();
    if (!messages_.empty()) {
        const auto& last = messages_.back();
        options.context = lemmy::text::single_line(lemmy::text::markdown_to_plain(last.content));
    }
    options.placeholder = "Write your message";
    options.submit = [this](const std::string& text, TextComposerScreen::Done done) {
        auto* client = host().client();
        if (!client) return;
        client->send_private_message(other_.id, text, guarded([this, done](lemmy::Result<lemmy::InboxItem> result) {
            if (auto* error = std::get_if<lemmy::Error>(&result)) {
                done(error);
                return;
            }
            messages_.push_back(std::get<lemmy::InboxItem>(result));
            show();
            host().toast("Message sent", ToastKind::Success);
            done(nullptr);
        }));
    };
    host().push(std::make_unique<TextComposerScreen>(host(), view_model(), assets(), std::move(options)));
}

bool ConversationScreen::handle_key(uint32_t key) {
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
            return true;
        case 'b':
        case LV_KEY_PREV:
            list_->page(-1);
            return true;
        case 'r':
        case LV_KEY_ENTER:
        case LV_KEY_RIGHT:
            if (!loading_) write();
            return true;
        case 'p':
            host().push(std::make_unique<ProfileScreen>(host(), view_model(), assets(), other_));
            return true;
        case 'g':
            reload();
            return true;
        case 't':
            view_model().toggle_dark_mode();
            return true;
        default:
            return false;
    }
}

} // namespace screen
