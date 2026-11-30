# Lemmy Zero

A keyboard-first [Lemmy](https://join-lemmy.org/) client for the
[M5Stack CardputerZero](https://docs.m5stack.com/), built with LVGL and C++.

The CardputerZero has a 320×170 screen and a small QWERTY keyboard, so Lemmy
Zero is designed around dense, text-first lists and single-key shortcuts
rather than touch gestures. The feature set is modelled on
[Voyager](https://github.com/aeharding/voyager), trimmed to what makes sense
on this hardware.

> **Status:** scaffold. The project builds the stock CardputerZero template UI;
> the Lemmy screens and API client are being built out per the
> [feature plan](docs/FEATURES.md).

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

## Proposed controls

All screens follow the same keymap; `?` shows it in a help popup.

| Key | Action |
|---|---|
| `↑` `↓` (or `k` `j`) | Move selection |
| `Enter` / `→` | Open post, expand comment |
| `Esc` / `←` | Back |
| `u` / `d` | Upvote / downvote |
| `s` | Save |
| `r` | Reply |
| `c` | Collapse / expand comment thread |
| `o` | Change sort |
| `f` | Switch feed (Subscribed / Local / All / Saved) |
| `/` | Search |
| `i` | Inbox |
| `p` | Profile / accounts |
| `n` | New post (in a community) |
| `Space` / `PgDn` | Page down |

## Building

Lemmy Zero is based on the
[CardputerZero application template](https://github.com/CardputerZero/Template)
(LVGL 9.5 + CMake). Desktop builds run in an SDL simulator at the device's
native 320×170 resolution; device builds cross-compile to aarch64 and package
as a `.deb`.

See [docs/BUILDING.md](docs/BUILDING.md) for full desktop, device and
packaging instructions. Quick start on Linux:

```bash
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

## Repository layout

```text
src/
├── app/         # lifecycle, assets, screen manager (from template)
├── lemmy/       # Lemmy API types + HTTP client (planned, see docs/LEMMY_API.md)
├── model/       # app state
├── viewmodel/   # UI-facing state and actions
├── view/        # LVGL screens and widgets
├── reactive/    # LVGL observer bindings
├── platform/    # keyboard, display, device status
└── main.cpp
docs/
├── FEATURES.md   # Voyager feature inventory and milestones
├── LEMMY_API.md  # endpoints, auth and versioning notes
└── BUILDING.md   # template build/packaging guide
```

## License

MIT. Portions derived from the CardputerZero template are © M5Stack and
the CardputerZero community, also under MIT.
