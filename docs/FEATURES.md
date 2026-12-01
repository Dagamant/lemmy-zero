# Feature plan

This is an inventory of [Voyager](https://github.com/aeharding/voyager)'s
user-facing features (from its README and `src/features/*`), with a decision
for each on whether it fits a 320×170 screen and a small keyboard.

**In** = planned, with a milestone. **Later** = useful but not until the core
is solid. **Out** = doesn't fit the hardware or the app.

## Design constraints

- **Screen:** 320×170. About 8–9 lines of 12–14 px text. Lists must be one or
  two lines per item; full post bodies are a scrolling reader view.
- **Input:** physical keyboard, no touch. Every swipe or long-press in Voyager
  becomes a single-key shortcut (see the keymap in the README).
- **Network:** Wi-Fi via the device's NetworkManager. All requests run off the
  LVGL thread with timeouts and a visible loading state.
- **Memory/CPU:** Raspberry Pi CM0 class. Prefer small page sizes (10–20
  items), lazy loading, and text over media.

## Feeds and browsing

| Voyager feature | Decision | Notes |
|---|---|---|
| Subscribed / Local / All feeds | **In – M1** | `v` switches feeds. Anonymous users get Local/All. |
| Post sorts (Hot, Active, New, Top Day/Week/…, Controversial, Scaled) | **In – M1** | `o` opens a sort picker. |
| Community feed | **In – M1** | Opened from a post header, search, or the subscriptions list. |
| Infinite scrolling | **In – M1** | Auto-fetch the next page near the end of the list. |
| Compact post layout | **In – M1** | The default and only layout: title, community, score, comment count, age. |
| Large/card post layout with inline media | **Out** | No room; the compact layout shows a 40 px thumbnail instead. |
| Mark read / hide read posts | **In – M2** | Opening a post marks it read. "Hide read posts" in the account menu (`a`). Mark-read-on-scroll is not done. |
| Hide individual posts | **In – M2** | `Del`. Lemmy 0.19.4+ `post/hide`. |
| Saved posts and comments | **In – M2** | `s`. Saved posts feed in the account menu; a saved-comments list is not done. |
| Favourite communities | **In – M5** | `s` in subscriptions or community info. Stored locally, listed first with ★. |
| Remember sort per community | **In – M5** | The sort picked in a community feed is saved for it. |
| Random community | **Later** | Cheap, but low value. |
| Crosspost display | **Later** | Show "crossposted to" line in post detail. |

## Posts and comments

| Voyager feature | Decision | Notes |
|---|---|---|
| Post detail (title, body, link) | **In – M1** | Body is rendered as plain text with light markdown (bold, italics, lists, links, quotes, code). |
| Threaded comments | **In – M1** | Indented by depth (capped visually at ~4 levels), lazy-load "more replies". |
| Comment sort (Hot, Top, New, Old, Controversial) | **In – M1** | |
| Collapse comment threads | **In – M1** | `e` toggles. |
| Single comment thread context view | **In – M4** | Opening a reply/mention from the inbox, or a comment from a profile, shows just that thread with the comment selected; "show all comments" switches to the full post. |
| Upvote / downvote posts and comments | **In – M2** | `u` / `d`. Respect instances with downvotes disabled. |
| Reply to posts and comments | **In – M3** | `r`. Full-screen text editor using the hardware keyboard. |
| Edit / delete own comments | **In – M3** | `m` on the comment. Delete asks first. |
| Create posts (text, link) | **In – M3** | `n`. Community (from your subscriptions), title, URL, body, NSFW flag. |
| Create posts with photo upload | **In – M3** | Simple file picker with preview for pictures stored on the device (JPEG, PNG, WebP, GIF), uploaded to pict-rs. No camera. |
| Edit / delete own posts | **In – M3** | `m` on the post. |
| Highlight new comments since last visit | **Later** | Needs local read-state tracking. |
| Open links | **In – 0.7** | `l` opens links in a built-in reader view (article text only, no JavaScript). A QR code to open them on a phone is still **Later**. |
| Images in posts | **In – M1** | Feed thumbnails, a large image in the post, full-screen viewer. JPEG/PNG decoded on device; pict-rs `?format=jpg&thumbnail=N` converts other formats. |
| Video, images inside comments/markdown | **Out** (video) / **Later** (inline images) | |
| Image gallery / zoom | **Partly – M1** | Full-screen viewer: full width, full size with 4-way panning, and fit. No multi-image galleries. |
| Markdown rich editor | **Out** | Plain text editor; markdown typed by hand. |
| Share post/comment as image | **Out** | |
| Share link | **Later** | Same QR-code approach as opening links. |

## Communities and users

| Voyager feature | Decision | Notes |
|---|---|---|
| Subscribe / unsubscribe | **In – M2** | `m` in a community feed or the subscriptions list. |
| Subscriptions list | **In – M2** | Alphabetical. Type-to-filter is not done (plain letters are arrow keys). |
| Community sidebar / info | **In – M4** | `h`. Description, member/active/post/comment counts, moderators (open their profiles), join/leave. |
| User profiles (posts, comments, score) | **In – M4** | Name, bio, post/comment counts, moderated communities, newest posts and comments (filterable). Lemmy 0.19 no longer reports a total score. |
| Block users / communities / instances | **In – M5** | From the post/comment `m` menu; Settings, Blocked lists and unblocks. |
| User tags (local notes on users) | **Later** | |

## Inbox and messaging

| Voyager feature | Decision | Notes |
|---|---|---|
| Replies, mentions | **In – M4** | `i`. Combined inbox list with filters, unread only, mark read/unread, mark all read, reply and vote in place. |
| Private messages | **In – M4** | Messages appear in the inbox; a conversation view per person (built from the newest 200 messages) to read and send. Message anyone from their profile or the post menu. |
| Unread count | **In – M4** | Envelope badge in the title bar, polled every 3 minutes while the app is open and refreshed when the inbox opens. |
| Push notifications | **Out** | No background service. |

## Accounts

| Voyager feature | Decision | Notes |
|---|---|---|
| Instance picker | **In – M1** | Short default list plus free-text entry. |
| Anonymous browsing | **In – M1** | |
| Login with username/password | **In – M2** | Includes TOTP 2FA prompt. JWT stored in `account.conf` next to the settings file with `0600` permissions; the password is never stored. One account at a time. |
| Multiple accounts and switcher | **In – M5** | Account menu, Switch account. Accounts on one or several instances. |
| Sign up | **Out** | Captcha and email verification; do it on a phone. |
| Biometric lock | **Out** | No hardware. |

## Search

| Voyager feature | Decision | Notes |
|---|---|---|
| Search posts, comments, communities, users | **In – M5** | `/` from a feed (scoped to the community in a community feed). One result type at a time; `Tab` switches. |
| Resolve federated URLs (`resolve_object`) | **Later** | |
| Trending communities | **Later** | Community list sorted by active. |

## Settings and filtering

| Voyager feature | Decision | Notes |
|---|---|---|
| Light / dark mode | **In – M1** | Template already supports this. |
| Default feed and sort | **In – M5** | Settings: feed at start, post sort, comment sort. |
| NSFW blur / hide | **In – M5** | Settings: hide NSFW posts, hide their images until opened (default), or show everything. |
| Filtered keywords and websites | **In – M5** | Client-side: title/body keywords and link hosts (with subdomains). |
| Show/hide votes, show user instance | **Later** | |
| Text size | **Later** | Two sizes at most. |
| Gestures, haptics, app icon, themes, two-column, device mode | **Out** | Touch- or platform-specific. |
| Reddit migration | **Out** | |
| Backup/sync settings | **Later** | Export config file. |

## Moderation and reporting

| Voyager feature | Decision | Notes |
|---|---|---|
| Report post/comment | **Later** | Simple reason text entry. |
| Mod queue, remove, lock, pin, ban, mod log | **Out** for now | Possible later for users who moderate, but not core. |

## Milestones

1. **M1 – Read-only browsing.** ✅ Done (desktop simulator): HTTP client and
   JSON types, instance picker, feed list, sort, post reader, threaded
   comments, pagination, theme, images (thumbnails, post image, full-screen
   viewer), letter arrow keys.
2. **M2 – Account & interaction.** ✅ Done: Login (+2FA), token storage, votes, save,
   subscribe, mark read, hide post, subscriptions list.
3. **M3 – Writing.** ✅ Done: Text editor screen, reply, edit/delete, create
   text/link/image posts with an on-device image picker.
4. **M4 – Inbox & people.** ✅ Done: Inbox (replies, mentions, PMs) with
   filters and mark read, unread badge, single-thread view, conversations,
   user profiles, community info.
5. **M5 – Polish.** ✅ Done: Search, multiple accounts, blocks, keyword and
   website filters, NSFW settings, favourites, default feed/sort, sort per
   community, settings screen.
