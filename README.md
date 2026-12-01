# Lemmy Zero

A keyboard-first [Lemmy](https://join-lemmy.org/) client for the
[M5Stack CardputerZero](https://docs.m5stack.com/), built with LVGL and C++.

The CardputerZero has a 320×170 screen and a small QWERTY keyboard, so Lemmy
Zero is designed around dense, text-first lists and single-key shortcuts
rather than touch gestures. The feature set is modelled on
[Voyager](https://github.com/aeharding/voyager), trimmed to what makes sense
on this hardware.

<p align="center">
  <img src="screenshot/lemmy-zero-feed.png" alt="Feed" width="320">
  <img src="screenshot/lemmy-zero-post.png" alt="Post" width="320">
  <img src="screenshot/lemmy-zero-viewer.png" alt="Image viewer" width="320">
  <img src="screenshot/lemmy-zero-reader.png" alt="Reader view" width="320">
</p>
<p align="center">
  <img src="screenshot/lemmy-zero-comments.png" alt="Comments" width="320">
  <img src="screenshot/lemmy-zero-instance.png" alt="Instance picker" width="320">
  <img src="screenshot/lemmy-zero-votes.png" alt="Votes and saved posts" width="320">
  <img src="screenshot/lemmy-zero-login.png" alt="Log in" width="320">
  <img src="screenshot/lemmy-zero-composer.png" alt="New post" width="320">
  <img src="screenshot/lemmy-zero-picker.png" alt="Image picker" width="320">
  <img src="screenshot/lemmy-zero-inbox.png" alt="Inbox" width="320">
  <img src="screenshot/lemmy-zero-profile.png" alt="Profile" width="320">
  <img src="screenshot/lemmy-zero-search.png" alt="Search" width="320">
  <img src="screenshot/lemmy-zero-settings.png" alt="Settings" width="320">
</p>

> **Status:** All five milestones work in the desktop simulator against the
> mock server: browsing, images, logging in (several accounts), voting,
> saving, subscribing, replying, creating, editing and deleting posts and
> comments (including image posts), the inbox and private messages,
> profiles, community info, search, blocks, filters and settings.
> Browsing and the keyboard have been tried on a CardputerZero. See the
> [feature plan](docs/FEATURES.md) for what's next.

## Feature plan at a glance

| Milestone | What you get |
|---|---|
| **M1 – Read-only browsing** ✅ | Pick an instance, browse Local/All feeds anonymously, sort, open a post, read threaded comments, page through results, see images. |
| **M2 – Account & interaction** ✅ | Log in (incl. 2FA), upvote/downvote, save, subscribe/unsubscribe, subscriptions list, saved posts, mark read, hide read posts, hide a post. |
| **M3 – Writing** ✅ | Reply to posts and comments, edit/delete your own, create text, link and image posts (pick a picture on the device, with preview). |
| **M4 – Inbox & people** ✅ | Inbox (replies, mentions, private messages), unread badge, single-thread view, user profiles, community info. |
| **M5 – Polish** ✅ | Search, multiple accounts, blocks, keyword and website filters, NSFW handling, favourite communities, sort per community, settings. |

The full Voyager feature inventory, with what is in, deferred, or out (and
why), is in [docs/FEATURES.md](docs/FEATURES.md). Lemmy API notes are in
[docs/LEMMY_API.md](docs/LEMMY_API.md).

## Controls

Every screen shows its main keys in the footer; `?` (or `Fn+H`) shows them all.
The CardputerZero has no arrow keys, so outside text fields the plain letters
`f` (up), `x` (down), `z` (left) and `c` (right) act as arrows, matching the
arrows printed on those keys. `Fn+F/X/Z/C` also work, and so do real arrow
keys in the desktop simulator. In text fields (the instance address, the
login form) the letters type normally, and `Sym` plus a key types the blue
symbol printed on it (for example `Sym+2` is `@` and `Sym+B` is `.`).

| Key | Feed | Post | Image |
|---|---|---|---|
| `f` `x` / `j` `k` | Move | Move; scrolls through long text first | Pan up / down |
| `Space` / `b` | Page down / up | Page down / up | Page down / up |
| `Enter` / `c` | Open post | On the post: show image, then open it full screen. On a comment: collapse, or load more replies | `Enter`: full width → full size → fit. `c`: pan right |
| `Esc` / `z` | Back (hold `Esc` on the first screen to exit) | Back | `Esc`: back. `z`: pan left |
| `p` | View the post's image full screen | View the image full screen | |
| `l` | Open the post's link in reader view | Open a link from the post (or the selected comment) in reader view | |
| `u` / `d` | Upvote / downvote (again to undo) | Upvote / downvote the post or selected comment | |
| `s` | Save / unsave | Save / unsave the post or selected comment | |
| `Del` | Hide the post (Lemmy 0.19.4+) | | |
| `a` | Account menu: inbox, your profile, subscriptions, saved posts, settings, switch account, log out (logged out: log in, saved accounts, switch instance, settings) | | |
| `/` | Search (in a community feed: search that community) | | |
| `r` | | Reply to the post, or to the selected comment | |
| `n` | New post (in a community feed it's preselected) | | |
| `m` | Join / leave (community feed and subscriptions list) | More: reply, edit / delete your own, the author's profile, message the author, community info, block the author, community or instance | |
| `o` | Sort posts | Sort comments | |
| `v` | Feed: Subscribed (logged in) / Local / All | | |
| `h` | Open the post's community; in a community feed, its info | Community info | |
| `e` | | Collapse / expand thread | |
| `i` | Inbox when logged in, otherwise switch instance | | |
| `g` | Back to top and refresh | Refresh comments | |
| `t` | Light / dark theme | Light / dark theme | Light / dark theme |
| `Fn+J` | Screenshot | Screenshot | Screenshot |

### Images

Posts with an image or a link preview show a thumbnail in the feed and a
larger image at the top of the post. Press `p` (in the feed or a post), or
`Enter` on the post, for the full-screen viewer. It opens at full screen
width (tall images scroll); `Enter` switches to full size, the image's own
pixels (up to 2048 px), where `f` `x` `z` `c` pan in all four directions, and
then to fit, the whole image on screen. In the viewer only `Esc` goes back,
since `z` pans left. JPEG and PNG are decoded on the device. Images hosted by
Lemmy (pict-rs) are requested pre-sized as JPEG, which also covers WebP, AVIF
and GIF (first frame). NSFW images stay hidden until you press `Enter` on the
post.

### Reader view

Press `l` to read a link without leaving the app. In the feed it opens the
post's link; in a post it lists the post's link and any links in its text (or
in the selected comment) to pick from. `Enter` on a link post that has no
picture opens its link too. The page is downloaded and reduced to the article
itself, like Safari's Reader: title, site, author and date, then the text,
headings, lists, quotes, code and pictures, without menus, ads, scripts,
sidebars or comments. Pictures load as you scroll to them.

In the reader, `f` `x` (or `j` `k`) scroll, `Space` / `b` page, `Home` /
`End` jump to the top or bottom, `l` lists the article's links (each opens in
another reader), `p` shows its pictures full screen, `g` reloads and `Esc`
goes back. A link to a picture opens the image viewer instead. Pages that
build their text with JavaScript, need a login, or sit behind a paywall can't
be shown; the reader then says so. Very long articles are cut after about
120,000 characters.

### Logging in

Press `a` and log in with your username (or email) and password; accounts
with two-factor login are asked for the code. The password is sent only to
your instance and is never stored. Lemmy Zero keeps the login token in
`~/.config/lemmy-zero/account.conf`, readable only by you; delete that file
(or choose Log out) to log out. Logging in opens your Subscribed feed.
Opening a post marks it read, and "Hide read posts" in Settings skips
posts you've already read.

You can stay logged in to several accounts, on one instance or several:
choose Switch account in the account menu, then "Add account here" (or
"Other instance" to pick another instance first and log in there). The same
list switches between them; switching opens that account's instance and
Subscribed feed. Log out forgets only the current account. When logged out,
the account menu lists your saved accounts to pick from.

### Writing

`r` in a post replies to the post, or to the selected comment. The reply
editor is a full-screen text box: type normally (`Enter` adds a new line),
then press `Tab` to move to **Send** and `Enter` to send. `Esc` asks before
throwing a draft away. `m` on your own post or comment offers edit and
delete (delete asks first).

`n` in a feed starts a new post. `Tab` (or `Up`/`Down` at the edge of a
field) moves between Community, Title, Link, Image, Body, NSFW and the
**Post** button; `Enter` picks the community, opens the image picker, flips
NSFW, or posts. Markdown in the body is typed by hand.

To post a picture, press `Enter` on **Image**. The picker opens in
the last folder you used, else `~/Pictures`, else your home folder, and lists
folders and JPEG, PNG, WebP and GIF files, with a preview of the selected one.
`f`/`x` move, `Enter` (or `c`) opens a folder or chooses the image, `z` or `Backspace`
goes up a folder, and `Esc` cancels. `Del` on the Image row removes the
chosen picture. When you post, the picture is uploaded to your instance's
image host (pict-rs) and becomes the post's link. Large photos can take a
while over Wi-Fi; instances usually cap uploads at a few MB.

### Inbox and people

When you're logged in, an envelope with a number in the title bar shows
unread replies, mentions and messages. It updates every three minutes while
the app is open. Press `i` in a feed (or pick Inbox in the `a` menu) to see
them, newest first; unread ones have a dot.

In the inbox, `Enter` opens a reply or mention in its thread: the post
with just that comment thread, the comment selected (choose "show all
comments" at the top to see the rest). On a message it opens the
conversation with that person, where `r` writes a new message. `r` in the
inbox replies straight away, `u`/`d` vote on a reply or mention, `m` marks one
read or unread, `a` marks everything read, `v` shows only replies, mentions or
messages, `o` shows only unread ones, and `p` opens the sender's profile.
Opening something marks it read.

Profiles show the person's name, bio, post and comment counts, the
communities they moderate, and their newest posts and comments (`v` switches
between both, posts and comments; `Enter` opens one; `w` sends them a
message). Open one from the `m` menu on a post or comment, or "My profile"
in the account menu. Community info (`h` in a post or community feed) shows
the description, member and activity counts and moderators; `m` joins or
leaves and `Enter` opens the feed or a moderator's profile.

### Search, settings and blocks

`/` in a feed opens search. Type and press `Enter`; `Tab` switches between
posts, comments, communities and users; `Down` moves into the results
(`Up` at the top, or `/`, goes back to the box) and `Enter` opens one. In a
community feed, `/` searches inside that community.

Settings (in the account menu) has the theme, the feed and sorts used at
start, NSFW posts (hide them, show them with the image hidden until you open
it, or show everything), hide read posts, filtered keywords and websites,
and your blocks. Filters run on the device: a post whose title or text
contains a filtered keyword, or that links to a filtered site (or any of its
subdomains), is left out of feeds. Add several at once, one per line; `Del`
removes one. A community feed remembers the sort you pick for it.

Block a user, community or instance from the `m` menu on a post or comment;
the server then leaves their content out. Settings, Blocked lists them and
`Enter` unblocks. In the subscriptions list, `s` marks a community as a
favourite (★); favourites are listed first. `s` on a community's info page
does the same.

## Building

Lemmy Zero is based on the
[CardputerZero application template](https://github.com/CardputerZero/Template)
(LVGL 9.5 + CMake). Desktop builds run in an SDL simulator at the device's
native 320×170 resolution; device builds cross-compile to aarch64 and package
as a `.deb`.

See [docs/BUILDING.md](docs/BUILDING.md) for full desktop, device and
packaging instructions. Quick start on Linux:

```bash
# Ubuntu/Debian dependencies (CMake 3.31+ is needed for the presets: pip install cmake)
sudo apt install build-essential ninja-build libsdl2-dev libfmt-dev libfreetype-dev \
    libpng-dev libjpeg-dev zlib1g-dev libcurl4-openssl-dev fonts-noto-cjk

cmake --preset linux-x86-64          # see CMakePresets.json for others
cmake --build --preset linux-x86-64-dbg
./build/linux-x86-64/Debug/lemmy-zero
```

To get an installable `.deb` without a local ARM toolchain, use the
CardputerZero AppBuilder's **Build DEB Package** workflow with this repo's URL,
then install it on the device:

```bash
scp LemmyZero_*_arm64.deb pi@<device-ip>:/tmp/
ssh pi@<device-ip> "sudo apt install /tmp/LemmyZero_*_arm64.deb"
```

## Developing without a device

Lemmy Zero reads and writes its settings in
`~/.config/lemmy-zero/lemmy-zero.conf` (instance, feed, sorts, theme). Set
`LEMMY_ZERO_INSTANCE` to override the instance for one run.

For offline work there is a small fake Lemmy server with sample data:

```bash
python3 tools/mock_lemmy_server.py --port 8536 &
LEMMY_ZERO_INSTANCE=http://localhost:8536 ./build/linux-x86-64/Debug/lemmy-zero
```

It accepts the logins `demo` / `password`, and `twofa` / `password` with 2FA
code `123456`, has a few unread replies, a mention and messages waiting for
`demo`, and keeps votes, saves, subscriptions, new posts, comments, messages and uploaded images
in memory.

Unit tests for the API client (JSON parsing, markdown-to-text, comment tree)
build with the desktop preset:

```bash
cmake --build --preset linux-x86-64-dbg --target lemmy_tests
./build/linux-x86-64/Debug/lemmy_tests
```

The desktop simulator uses the system Noto Sans CJK font when it is installed
(`sudo apt install fonts-noto-cjk`), which matches the device; otherwise it
falls back to LVGL's built-in font, which lacks some symbols.

## Repository layout

```text
src/
├── app/         # lifecycle, navigator (screen stack), UI-thread dispatcher, config
├── lemmy/       # Lemmy v3 API client (libcurl + nlohmann/json), parsing, text helpers
├── model/       # settings
├── viewmodel/   # UI-facing state (title, theme)
├── view/
│   ├── screens/ # instance picker, feed, post
│   └── widgets/ # title bar, keyboard-driven list, picker popup, toast, help
├── reactive/    # LVGL observer bindings (from template)
├── platform/    # keyboard (evdev), display, device status
└── main.cpp
tests/           # host unit tests + JSON fixtures
tools/           # mock Lemmy server
docs/
├── FEATURES.md   # Voyager feature inventory and milestones
├── LEMMY_API.md  # endpoints, auth and versioning notes
└── BUILDING.md   # template build/packaging guide
```

## License

MIT. Portions derived from the CardputerZero template are © M5Stack and
the CardputerZero community, also under MIT.
