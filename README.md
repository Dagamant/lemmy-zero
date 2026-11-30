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
</p>
<p align="center">
  <img src="screenshot/lemmy-zero-comments.png" alt="Comments" width="320">
  <img src="screenshot/lemmy-zero-instance.png" alt="Instance picker" width="320">
</p>

> **Status:** M1 (read-only browsing) works in the desktop simulator: pick an
> instance, browse Local/All or a community, change sort, read posts and
> threaded comments. It has not been run on a real CardputerZero yet. See the
> [feature plan](docs/FEATURES.md) for what's next.

## Feature plan at a glance

| Milestone | What you get |
|---|---|
| **M1 – Read-only browsing** | Pick an instance, browse Subscribed/Local/All feeds anonymously, sort, open a post, read threaded comments, page through results. |
| **M2 – Account & interaction** | Log in (incl. 2FA), upvote/downvote, save, subscribe/unsubscribe, mark read, hide read posts. |
| **M3 – Writing** | Reply to posts and comments, edit/delete your own, create text and link posts. |
| **M4 – Inbox & people** | Replies, mentions, private messages, unread badge, user profiles, community info. |
| **M5 – Polish** | Search, multiple accounts, blocks, keyword filters, NSFW handling, favourites, settings, image thumbnails. |

The full Voyager feature inventory, with what is in, deferred, or out (and
why), is in [docs/FEATURES.md](docs/FEATURES.md). Lemmy API notes are in
[docs/LEMMY_API.md](docs/LEMMY_API.md).

## Controls

Every screen shows its main keys in the footer; `?` (or `Fn+H`) shows them all.
On the CardputerZero, arrow keys are `Fn+F` (up), `Fn+X` (down), `Fn+Z` (left)
and `Fn+C` (right), so the letter shortcuts below are usually quicker.

| Key | Feed | Post |
|---|---|---|
| `j` `k` / `↑` `↓` | Move | Move; scrolls through long text first |
| `Space` / `b` | Page down / up | Page down / up |
| `Enter` / `→` | Open post | Collapse comment, or load more replies |
| `Esc` / `←` | Back (hold `Esc` on the first screen to exit) | Back |
| `o` | Sort posts | Sort comments |
| `f` | Feed: Local / All | |
| `c` | Open the post's community | Collapse / expand thread |
| `i` | Switch instance | |
| `g` | Back to top and refresh | Refresh comments |
| `t` | Light / dark theme | Light / dark theme |
| `Fn+J` | Screenshot | Screenshot |

Planned for later milestones: `u`/`d` vote, `s` save, `r` reply, `n` new post,
`/` search, `m` inbox.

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
