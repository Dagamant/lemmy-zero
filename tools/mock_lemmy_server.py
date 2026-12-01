#!/usr/bin/env python3
"""A tiny fake Lemmy v3 API for developing Lemmy Zero without a real instance.

Serves made-up sample data for the read-only endpoints the app uses in M1:
/api/v3/site, /post/list, /post, /comment/list. Responses follow the
Lemmy 0.19 JSON shapes. Comments and posts can be written, edited and
deleted, and images uploaded to /pictrs/image. Accounts: log in as "demo" / "password", or
"twofa" / "password" with 2FA code 123456. Votes, saves, read marks, hidden
posts and subscriptions are kept in memory per user. "demo" has a seeded
inbox (replies, a mention, private messages); profiles (/user), community
info (/community), sending messages, /search and blocks work too. Also serves generated sample images under
/pictrs/image/ (needs Pillow), honoring pict-rs' ?format=jpg&thumbnail=N.

    python3 tools/mock_lemmy_server.py --port 8536
    LEMMY_ZERO_INSTANCE=http://localhost:8536 ./build/linux-x86-64/Debug/lemmy-zero
"""

import argparse
import copy
import threading
import io
import os
import math
import datetime as dt
import json
import random
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

HOST = "mock.lemmy"
# Replaced with the address the client used, so image URLs point back here.
BASE = "http://__mock_base__"

# name -> (width, height, style). Styles are drawn by make_image().
IMAGES = {
    "sunset.jpeg": (1200, 800, "sunset"),
    "tower.jpeg": (600, 1400, "tower"),
    "badge.png": (512, 512, "badge"),
    "panorama.jpeg": (2000, 500, "sunset"),
    "grid.webp": (900, 900, "grid"),
    "grid.jpeg": (900, 900, "grid"),
    "preview.jpeg": (800, 420, "grid"),
}


def image_for_post(i):
    """(url, thumbnail_url) for post i: a mix of image, link and text posts."""
    pic = lambda name: f"{BASE}/pictrs/image/{name}"
    if i % 4 == 1:
        name = ["sunset.jpeg", "tower.jpeg", "badge.png", "panorama.jpeg"][(i // 4) % 4]
        return pic(name), pic(name)
    if i == 2:
        # WebP the app can't decode itself; the pict-rs JPEG conversion still works.
        return pic("grid.webp"), pic("grid.jpeg")
    if i % 3 == 0:
        # Served by this server as a news-style page, for the reader view.
        return f"{BASE}/articles/{i}", (pic("preview.jpeg") if i % 2 == 0 else None)
    return None, None


def make_image(name, fmt=None, max_size=None):
    from PIL import Image, ImageDraw  # imported lazily so the API works without Pillow

    w, h, style = IMAGES[name]
    if style == "badge":
        img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        d.ellipse((16, 16, w - 16, h - 16), fill=(0, 160, 120, 255), outline=(255, 255, 255, 255), width=12)
        d.rectangle((w // 2 - 40, 120, w // 2 + 40, h - 120), fill=(255, 255, 255, 230))
        d.rectangle((140, h // 2 - 40, w - 140, h // 2 + 40), fill=(255, 255, 255, 230))
    elif style == "grid":
        img = Image.new("RGB", (w, h), (30, 30, 40))
        d = ImageDraw.Draw(img)
        for x in range(0, w, 60):
            for y in range(0, h, 60):
                if (x // 60 + y // 60) % 2 == 0:
                    d.rectangle((x, y, x + 59, y + 59), fill=(80 + x * 150 // w, 60, 180 - y * 120 // h))
    else:
        img = Image.new("RGB", (w, h))
        d = ImageDraw.Draw(img)
        for y in range(h):
            t = y / h
            d.line((0, y, w, y), fill=(int(250 - 120 * t), int(140 - 90 * t), int(60 + 120 * t)))
        if style == "sunset":
            r = min(w, h) // 5
            d.ellipse((w // 2 - r, int(h * 0.55) - r, w // 2 + r, int(h * 0.55) + r), fill=(255, 220, 120))
            d.rectangle((0, int(h * 0.7), w, h), fill=(20, 40, 70))
        else:
            d.rectangle((w // 2 - 60, h // 4, w // 2 + 60, h), fill=(40, 40, 50))
            d.polygon([(w // 2 - 60, h // 4), (w // 2, h // 10), (w // 2 + 60, h // 4)], fill=(40, 40, 50))
            for k in range(8):
                y = h // 4 + 40 + k * 110
                d.rectangle((w // 2 - 35, y, w // 2 + 35, y + 50), fill=(255, 230, 150))
    if max_size:
        img.thumbnail((max_size, max_size))
    out = io.BytesIO()
    ext = fmt or name.rsplit(".", 1)[1]
    if ext in ("jpg", "jpeg"):
        img.convert("RGB").save(out, "JPEG", quality=85)
        return out.getvalue(), "image/jpeg"
    if ext == "png":
        img.save(out, "PNG")
        return out.getvalue(), "image/png"
    img.convert("RGB").save(out, "WEBP")
    return out.getvalue(), "image/webp"
NOW = dt.datetime.now(dt.timezone.utc)

COMMUNITIES = [
    (1, "cardputer", "Cardputer", True),
    (2, "technology", "Technology", True),
    (3, "selfhosted", "Self-hosted", False),
    (4, "linux", "Linux", False),
    (5, "retrocomputing", "Retro Computing", True),
    (6, "photography", "Photography", False),
]
USERS = ["ada", "grace", "linus_t", "kat", "ozzy", "mira", "theo", "quinn", "rae", "sol"]

TITLES = [
    "My Cardputer Zero arrived today, first impressions",
    "What's the smallest keyboard you can actually type on all day?",
    "Running a Lemmy client on a 320x170 screen: what features matter most?",
    "Self-hosting on a Raspberry Pi Zero 2 W: a year later",
    "PSA: back up your config files before upgrading",
    "Show off your desk setup (small device edition)",
    "Which terminal font is most readable at 11 px?",
    "I built a case for my handheld out of an old tin",
    "Federation explained in under 300 words",
    "Is there a good offline RSS reader for tiny Linux devices?",
    "Weekly thread: what are you working on?",
    "Restored a 1984 portable computer, here's the process",
    "Battery life tips for always-on handhelds",
    "TIL you can navigate most TUIs with just hjkl",
    "Low light photo with a phone vs. a 20 year old compact camera",
    "Why I moved my notes to plain text files",
]

BODIES = [
    "",
    "Short body with **bold**, *italics* and a [link](http://__mock_base__/articles/info). "
    "More in [the docs](http://__mock_base__/articles/docs) and http://__mock_base__/articles/bare.",
    "Some thoughts:\n\n* Keyboard feels better than expected\n* Screen is sharp but small\n* Battery lasts most of a day\n\n> Overall I'm impressed.\n\nWhat would you like me to test?",
    "## Setup\n\nI used `docker compose` and a USB SSD.\n\n```\nservices:\n  app:\n    image: example/app\n```\n\nHappy to answer questions.",
]

COMMENT_TEXTS = [
    "Great write-up, thanks for sharing!",
    "I had the same issue. Updating the firmware fixed it for me.",
    "Counterpoint: smaller screens force you to focus on what matters.",
    "This is the kind of post I come here for.",
    "Do you have a link to the case files? I'd love to print one.",
    "Agreed. Also worth checking the power supply, cheap ones cause weird resets.",
    "Long comment incoming. I've been running a similar setup for a while and there "
    "are a few things I'd do differently. First, put the database on its own disk, "
    "because SD cards wear out faster than you'd think under constant writes. Second, "
    "keep a written list of every service and port you expose, it makes upgrades much "
    "less stressful. Third, automate backups and actually test a restore at least once. "
    "Finally, don't be afraid to tear it all down and rebuild from your notes; it's the "
    "best way to find out whether those notes are any good.",
    "lol",
    "Which model is this?",
    "> Battery lasts most of a day\n\nThat's better than I expected for that size.",
]


def iso(minutes_ago):
    return (NOW - dt.timedelta(minutes=minutes_ago)).strftime("%Y-%m-%dT%H:%M:%S.%fZ")


def person(i):
    name = USERS[i % len(USERS)]
    local = i % 3 != 0
    host = HOST if local else "other.example"
    return {
        "id": 100 + i % len(USERS), "name": name, "display_name": None, "banned": False,
        "published": iso(100000), "actor_id": f"https://{host}/u/{name}", "local": local,
        "deleted": False, "bot_account": name == "sol", "instance_id": 1 if local else 2,
    }


def community(cid):
    c = next(c for c in COMMUNITIES if c[0] == cid)
    host = HOST if c[3] else "lemmy.example"
    return {
        "id": c[0], "name": c[1], "title": c[2], "description": f"All about {c[2].lower()}.",
        "removed": False, "published": iso(200000), "nsfw": False,
        "actor_id": f"https://{host}/c/{c[1]}", "local": c[3], "hidden": False,
        "posting_restricted_to_mods": False, "instance_id": 1 if c[3] else 3,
        "visibility": "Public",
    }


def build_posts():
    rng = random.Random(7)
    posts = []
    for i in range(48):
        cid = COMMUNITIES[i % len(COMMUNITIES)][0]
        title = TITLES[i % len(TITLES)] + ("" if i < len(TITLES) else f" (part {i // len(TITLES) + 1})")
        score = rng.randint(-5, 2500)
        posts.append({
            "post": {
                "id": 1000 + i, "name": title,
                "url": image_for_post(i)[0], "thumbnail_url": image_for_post(i)[1],
                "body": BODIES[i % len(BODIES)] or None,
                "creator_id": 100 + i % len(USERS), "community_id": cid, "removed": False,
                "locked": i == 4, "published": iso(15 + i * 47), "deleted": False,
                "nsfw": i == 9, "ap_id": f"https://{HOST}/post/{1000 + i}", "local": True,
                "language_id": 0, "featured_community": False, "featured_local": i == 0,
            },
            "creator": person(i), "community": community(cid),
            "creator_banned_from_community": False, "banned_from_community": False,
            "creator_is_moderator": False, "creator_is_admin": False,
            "counts": {"post_id": 1000 + i, "comments": 0, "score": score,
                       "upvotes": score + 10, "downvotes": 10, "published": iso(15 + i * 47),
                       "newest_comment_time": iso(5)},
            "subscribed": "NotSubscribed", "saved": False, "read": False, "hidden": False,
            "creator_blocked": False, "unread_comments": 0,
        })
    return posts


def build_comments(posts):
    rng = random.Random(11)
    comments = {}
    next_id = 5000

    def add(post_id, parent_path, depth, n_children):
        nonlocal next_id
        made = []
        for _ in range(n_children):
            cid = next_id
            next_id += 1
            path = f"{parent_path}.{cid}"
            c = {
                "comment": {
                    "id": cid, "creator_id": 0, "post_id": post_id,
                    "content": COMMENT_TEXTS[rng.randrange(len(COMMENT_TEXTS))],
                    "removed": False, "published": iso(rng.randint(1, 600)),
                    "deleted": rng.random() < 0.04, "ap_id": f"https://{HOST}/comment/{cid}",
                    "local": True, "path": path, "distinguished": False, "language_id": 0,
                },
                "creator": person(rng.randrange(30)), "post": {}, "community": {},
                "counts": {"comment_id": cid, "score": rng.randint(-3, 300), "upvotes": 1,
                           "downvotes": 0, "published": iso(10), "child_count": 0},
                "creator_banned_from_community": False, "banned_from_community": False,
                "creator_is_moderator": False, "creator_is_admin": False,
                "subscribed": "NotSubscribed", "saved": False, "creator_blocked": False,
            }
            if c["comment"]["deleted"]:
                c["comment"]["content"] = ""
            comments.setdefault(post_id, []).append(c)
            children = add(post_id, path, depth + 1,
                           rng.choice([0, 0, 1, 1, 2]) if depth < 9 else 0)
            c["counts"]["child_count"] = len(children) + sum(
                ch["counts"]["child_count"] for ch in children)
            made.append(c)
        return made

    for p in posts:
        pid = p["post"]["id"]
        top = 0 if pid % 7 == 3 else rng.randint(2, 9)
        if pid == 1000:
            top = 60  # enough for a second page of comments
        roots = add(pid, "0", 0, top)
        p["counts"]["comments"] = len(comments.get(pid, []))
    return comments


POSTS = build_posts()
COMMENTS = build_comments(POSTS)
# ada moderates the first two communities
MODERATORS = {1: [0, 4], 2: [0]}


# ---- accounts and per-user state (in memory) ----

ACCOUNTS = {  # username -> (password, totp or None, person id)
    "demo": ("password", None, 900),
    "twofa": ("password", "123456", 901),
}
REVOKED = set()
LOCK = threading.Lock()


class UserState:
    def __init__(self, name):
        self.name = name
        self.post_votes = {}
        self.comment_votes = {}
        self.saved_posts = set()
        self.saved_comments = set()
        self.read = set()
        self.hidden = set()
        # demo starts subscribed to two communities
        self.follows = {1, 6}
        self.blocked_people = set()
        self.blocked_communities = set()
        self.blocked_instances = set()


STATES = {}
UPLOADS = {}  # name -> (bytes, content type)
NEXT_IDS = {"post": 2000, "comment": 9100, "upload": 1, "message": 100}


INSTANCES = {1: HOST, 2: "other.example", 3: "lemmy.example"}


def is_blocked(user, post):
    if not user or user == "invalid":
        return False
    return (post["creator"]["id"] in user.blocked_people
            or post["community"]["id"] in user.blocked_communities
            or post["community"].get("instance_id") in user.blocked_instances
            or post["creator"].get("instance_id") in user.blocked_instances)


def account_person(name):
    pid = ACCOUNTS[name][2]
    return {"id": pid, "name": name, "display_name": None,
            "actor_id": f"https://{HOST}/u/{name}", "local": True,
            "bot_account": False, "banned": False, "deleted": False,
            "published": iso(500000), "bio": "Testing Lemmy Zero on a tiny keyboard."}


def make_comment(cid, post_id, creator, content, parent_path="0", minutes_ago=30):
    return {
        "comment": {"id": cid, "creator_id": creator["id"], "post_id": post_id, "content": content,
                    "removed": False, "published": iso(minutes_ago), "deleted": False,
                    "ap_id": f"https://{HOST}/comment/{cid}", "local": True,
                    "path": f"{parent_path}.{cid}", "distinguished": False, "language_id": 0},
        "creator": creator, "post": {}, "community": {},
        "counts": {"comment_id": cid, "score": 3, "upvotes": 3, "downvotes": 0,
                   "published": iso(minutes_ago), "child_count": 0},
        "creator_banned_from_community": False, "banned_from_community": False,
        "creator_is_moderator": False, "creator_is_admin": False,
        "subscribed": "NotSubscribed", "saved": False, "creator_blocked": False,
    }


# Inbox records (comment replies, mentions, private messages).
REPLIES = []   # {id, recipient_id, comment_id, read, published}
MENTIONS = []  # same shape
MESSAGES = []  # {id, creator, recipient, content, read, deleted, published}
BIOS = {100: "Retro hardware, tiny keyboards and too many SD cards.",
        103: "Photographer. Mostly film, sometimes phones."}


def seed_inbox():
    demo = account_person("demo")
    own = make_comment(9001, 1002, demo, "I'd want the inbox first, honestly.", minutes_ago=240)
    own["counts"]["child_count"] = 2
    r1 = make_comment(9002, 1002, person(0), "Agreed, replies are what I check most.", own["comment"]["path"], 25)
    r2 = make_comment(9003, 1002, person(3), "Inbox plus votes covers most of what I do.", own["comment"]["path"], 90)
    mention = make_comment(9004, 1000, person(5), "@demo you should try this on your Cardputer!", minutes_ago=45)
    for c in (own, r1, r2, mention):
        COMMENTS.setdefault(c["comment"]["post_id"], []).append(c)
    for p in POSTS:
        if p["post"]["id"] in (1000, 1002):
            p["counts"]["comments"] = len(COMMENTS.get(p["post"]["id"], []))
    REPLIES.append({"id": 1, "recipient_id": demo["id"], "comment_id": 9002, "read": False, "published": iso(25)})
    REPLIES.append({"id": 2, "recipient_id": demo["id"], "comment_id": 9003, "read": True, "published": iso(90)})
    MENTIONS.append({"id": 1, "recipient_id": demo["id"], "comment_id": 9004, "read": False, "published": iso(45)})
    for i, (creator, recipient, text, ago, read) in enumerate([
        (person(9), demo, "Welcome to Mock Lemmy! This is an automated message.", 300, False),
        (person(0), demo, "Hey, saw your comment about the inbox. Are you building a client?", 120, True),
        (demo, person(0), "Yes! For the Cardputer Zero. It has a tiny keyboard.", 100, True),
        (person(0), demo, "Nice, let me know when I can test it.", 30, False),
    ], start=1):
        MESSAGES.append({"id": i, "creator": creator, "recipient": recipient, "content": text,
                         "read": read, "deleted": False, "published": iso(ago)})


def full_comment(c, user):
    v = view_comment(c, user)
    post = find_post(c["comment"]["post_id"])
    if post:
        v["post"] = post["post"]
        v["community"] = post["community"]
    return v


def message_view(m):
    pm = {k: m[k] for k in ("id", "content", "read", "deleted", "published")}
    pm.update({"creator_id": m["creator"]["id"], "recipient_id": m["recipient"]["id"],
               "ap_id": f"https://{HOST}/private_message/{m['id']}", "local": True})
    return {"private_message": pm, "creator": m["creator"], "recipient": m["recipient"]}


def find_person(pid):
    for name, account in ACCOUNTS.items():
        if account[2] == pid:
            return account_person(name)
    if 100 <= pid < 100 + len(USERS):
        return person(pid - 100)
    return None


def page_of(items, q, default_limit=20):
    limit = int(q.get("limit", default_limit))
    page = int(q.get("page", 1))
    return items[(page - 1) * limit: page * limit]


def new_id(kind):
    with LOCK:
        NEXT_IDS[kind] += 1
        return NEXT_IDS[kind]


def state_for(name):
    with LOCK:
        if name not in STATES:
            STATES[name] = UserState(name)
        return STATES[name]


def find_post(pid):
    return next((p for p in POSTS if p["post"]["id"] == pid), None)


def find_comment(cid):
    for cs in COMMENTS.values():
        for c in cs:
            if c["comment"]["id"] == cid:
                return c
    return None


def sub_state(user, community_id):
    return "Subscribed" if user and community_id in user.follows else "NotSubscribed"


def view_post(p, user):
    v = copy.deepcopy(p)
    if not user:
        return v
    pid = v["post"]["id"]
    vote = user.post_votes.get(pid, 0)
    v["my_vote"] = vote
    v["counts"]["score"] += vote
    if vote == 1:
        v["counts"]["upvotes"] += 1
    if vote == -1:
        v["counts"]["downvotes"] += 1
    v["saved"] = pid in user.saved_posts
    v["read"] = pid in user.read
    v["hidden"] = pid in user.hidden
    v["subscribed"] = sub_state(user, v["community"]["id"])
    return v


def view_comment(c, user):
    v = copy.deepcopy(c)
    if not user:
        return v
    cid = v["comment"]["id"]
    vote = user.comment_votes.get(cid, 0)
    v["my_vote"] = vote
    v["counts"]["score"] += vote
    v["saved"] = cid in user.saved_comments
    return v


def view_community(cid, user):
    c = next(c for c in COMMUNITIES if c[0] == cid)
    return {"community": community(cid), "subscribed": sub_state(user, cid), "blocked": False,
            "counts": {"community_id": cid, "subscribers": 1000 + cid * 37, "posts": 8, "comments": 90,
                       "users_active_month": 40 + cid * 3}}


def my_user(user):
    pid = ACCOUNTS[user.name][2]
    return {
        "local_user_view": {
            "local_user": {"id": pid, "person_id": pid, "show_nsfw": False},
            "person": {"id": pid, "name": user.name, "display_name": None,
                       "actor_id": f"https://{HOST}/u/{user.name}", "local": True,
                       "bot_account": False, "banned": False, "deleted": False,
                       "published": iso(500000)},
            "counts": {"person_id": pid, "post_count": 0, "comment_count": 0},
        },
        "follows": [{"community": community(cid), "follower": {}} for cid in sorted(user.follows)],
        "moderates": [],
        "community_blocks": [{"person": {}, "community": community(cid)} for cid in sorted(user.blocked_communities)],
        "instance_blocks": [{"person": {}, "instance": {"id": iid, "domain": INSTANCES.get(iid, "unknown")}}
                            for iid in sorted(user.blocked_instances)],
        "person_blocks": [{"person": {}, "target": find_person(pid)} for pid in sorted(user.blocked_people)],
        "discussion_languages": [],
    }

SITE = {
    "site_view": {
        "site": {"id": 1, "name": "Mock Lemmy", "description": "Fake data for development",
                 "published": iso(300000), "actor_id": f"https://{HOST}/", "instance_id": 1},
        "local_site": {"id": 1, "site_id": 1, "enable_downvotes": True},
        "counts": {"site_id": 1, "users": 10, "posts": len(POSTS), "comments": 0,
                   "communities": len(COMMUNITIES)},
    },
    "admins": [], "version": "0.19.5", "all_languages": [], "discussion_languages": [],
    "taglines": [], "custom_emojis": [], "blocked_urls": [],
}


def sort_posts(posts, sort):
    if sort == "New":
        return sorted(posts, key=lambda p: p["post"]["published"], reverse=True)
    if sort == "Old":
        return sorted(posts, key=lambda p: p["post"]["published"])
    if sort.startswith("Top") or sort == "Controversial":
        return sorted(posts, key=lambda p: p["counts"]["score"], reverse=True)
    if sort == "MostComments":
        return sorted(posts, key=lambda p: p["counts"]["comments"], reverse=True)
    return posts  # Hot/Active/Scaled: generation order


def depth_of(path):
    return path.count(".") - 1


class Handler(BaseHTTPRequestHandler):
    def send_json(self, status, body):
        base = "http://" + (self.headers.get("Host") or "localhost")
        data = json.dumps(body).replace(BASE, base).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def auth_user(self):
        header = self.headers.get("Authorization", "")
        if not header.startswith("Bearer "):
            return None
        token = header[7:]
        if token in REVOKED or not token.startswith("token-") or token[6:] not in ACCOUNTS:
            return "invalid"
        return state_for(token[6:])

    def read_body(self):
        length = int(self.headers.get("Content-Length") or 0)
        raw = self.rfile.read(length) if length else b"{}"
        try:
            return json.loads(raw or b"{}")
        except ValueError:
            return {}

    def do_POST(self):
        self.handle_write()

    def do_PUT(self):
        self.handle_write()

    def handle_upload(self, user):
        import email.parser
        import email.policy
        length = int(self.headers.get("Content-Length") or 0)
        raw = self.rfile.read(length)
        msg = email.parser.BytesParser(policy=email.policy.default).parsebytes(
            b"Content-Type: " + self.headers["Content-Type"].encode() + b"\r\n\r\n" + raw)
        for part in msg.iter_parts():
            if part.get_param("name", header="content-disposition") == "images[]":
                data = part.get_payload(decode=True)
                ctype = part.get_content_type()
                ext = {"image/png": "png", "image/webp": "webp", "image/gif": "gif"}.get(ctype, "jpeg")
                name = f"upload{new_id('upload')}.{ext}"
                UPLOADS[name] = (data, ctype)
                print(f"mock-lemmy: {user.name} uploaded {name} ({len(data)} bytes)")
                return self.send_json(201, {"msg": "ok", "files": [{"file": name, "delete_token": "tok"}]})
        return self.send_json(400, {"msg": "no images[] field"})

    def handle_write(self):
        path = urlparse(self.path).path
        if path == "/pictrs/image":
            user = self.auth_user()
            if user is None or user == "invalid":
                return self.send_json(401, {"msg": "not_logged_in"})
            return self.handle_upload(user)
        body = self.read_body()

        if path == "/api/v3/user/login":
            name = body.get("username_or_email", "").split("@")[0].lower()
            account = ACCOUNTS.get(name)
            if not account or body.get("password") != account[0]:
                return self.send_json(400, {"error": "incorrect_login"})
            if account[1]:
                if not body.get("totp_2fa_token"):
                    return self.send_json(400, {"error": "missing_totp_token"})
                if body["totp_2fa_token"] != account[1]:
                    return self.send_json(400, {"error": "incorrect_totp_token"})
            token = f"token-{name}"
            REVOKED.discard(token)
            return self.send_json(200, {"jwt": token, "registration_created": False,
                                        "verify_email_sent": False})

        user = self.auth_user()
        if user is None or user == "invalid":
            return self.send_json(401, {"error": "not_logged_in"})

        me_id = ACCOUNTS[user.name][2]

        if path in ("/api/v3/comment/mark_as_read", "/api/v3/user/mention/mark_as_read"):
            records, key, out_key = (REPLIES, "comment_reply_id", "comment_reply_view") if "comment" in path \
                else (MENTIONS, "person_mention_id", "person_mention_view")
            rec = next((r for r in records if r["id"] == int(body.get(key, 0)) and r["recipient_id"] == me_id), None)
            if not rec:
                return self.send_json(404, {"error": "couldnt_update_comment_reply"})
            rec["read"] = bool(body.get("read"))
            return self.send_json(200, {out_key: {}})

        if path == "/api/v3/private_message/mark_as_read":
            msg = next((m for m in MESSAGES if m["id"] == int(body.get("private_message_id", 0))
                        and m["recipient"]["id"] == me_id), None)
            if not msg:
                return self.send_json(404, {"error": "couldnt_update_private_message"})
            msg["read"] = bool(body.get("read"))
            return self.send_json(200, {"private_message_view": message_view(msg)})

        if path == "/api/v3/user/mark_all_as_read":
            for r in REPLIES + MENTIONS:
                if r["recipient_id"] == me_id:
                    r["read"] = True
            for m in MESSAGES:
                if m["recipient"]["id"] == me_id:
                    m["read"] = True
            return self.send_json(200, {"replies": []})

        if path == "/api/v3/private_message" and self.command == "POST":
            recipient = find_person(int(body.get("recipient_id", 0)))
            if not recipient:
                return self.send_json(404, {"error": "couldnt_find_person"})
            if not body.get("content", "").strip():
                return self.send_json(400, {"error": "couldnt_create_private_message"})
            msg = {"id": new_id("message"), "creator": account_person(user.name), "recipient": recipient,
                   "content": body["content"], "read": False, "deleted": False, "published": iso(0)}
            MESSAGES.append(msg)
            return self.send_json(200, {"private_message_view": message_view(msg)})

        if path in ("/api/v3/user/block", "/api/v3/community/block", "/api/v3/site/block"):
            kind = path.split("/")[3]
            key, target = {"user": ("person_id", user.blocked_people),
                           "community": ("community_id", user.blocked_communities),
                           "site": ("instance_id", user.blocked_instances)}[kind]
            tid = int(body.get(key, 0))
            if kind == "user" and tid == me_id:
                return self.send_json(400, {"error": "cant_block_yourself"})
            if kind == "site" and tid == 1:
                return self.send_json(400, {"error": "cant_block_local_instance"})
            if body.get("block"):
                target.add(tid)
            else:
                target.discard(tid)
            return self.send_json(200, {"blocked": bool(body.get("block"))})

        if path == "/api/v3/user/logout":
            REVOKED.add(self.headers["Authorization"][7:])
            return self.send_json(200, {"success": True})

        if path in ("/api/v3/post/like", "/api/v3/post/save"):
            post = find_post(int(body.get("post_id", 0)))
            if not post:
                return self.send_json(404, {"error": "couldnt_find_post"})
            pid = post["post"]["id"]
            with LOCK:
                if path.endswith("like"):
                    score = int(body.get("score", 0))
                    if score == -1 and not SITE["site_view"]["local_site"]["enable_downvotes"]:
                        return self.send_json(400, {"error": "downvotes_are_disabled"})
                    user.post_votes[pid] = score
                    user.read.add(pid)
                elif body.get("save"):
                    user.saved_posts.add(pid)
                else:
                    user.saved_posts.discard(pid)
            return self.send_json(200, {"post_view": view_post(post, user)})

        if path in ("/api/v3/comment/like", "/api/v3/comment/save"):
            comment = find_comment(int(body.get("comment_id", 0)))
            if not comment:
                return self.send_json(404, {"error": "couldnt_find_comment"})
            cid = comment["comment"]["id"]
            with LOCK:
                if path.endswith("like"):
                    user.comment_votes[cid] = int(body.get("score", 0))
                elif body.get("save"):
                    user.saved_comments.add(cid)
                else:
                    user.saved_comments.discard(cid)
            return self.send_json(200, {"comment_view": view_comment(comment, user),
                                        "recipient_ids": []})

        if path == "/api/v3/comment" and self.command == "POST":
            post = find_post(int(body.get("post_id", 0)))
            if not post:
                return self.send_json(404, {"error": "couldnt_find_post"})
            if post["post"]["locked"]:
                return self.send_json(400, {"error": "locked"})
            pid = post["post"]["id"]
            cid = new_id("comment")
            parent_path = "0"
            if body.get("parent_id"):
                parent = find_comment(int(body["parent_id"]))
                if not parent:
                    return self.send_json(404, {"error": "couldnt_find_comment"})
                parent_path = parent["comment"]["path"]
                parent["counts"]["child_count"] += 1
            me = my_user(user)["local_user_view"]["person"]
            c = {
                "comment": {"id": cid, "creator_id": me["id"], "post_id": pid, "content": body.get("content", ""),
                            "removed": False, "published": iso(0), "deleted": False,
                            "ap_id": f"https://{HOST}/comment/{cid}", "local": True,
                            "path": f"{parent_path}.{cid}", "distinguished": False, "language_id": 0},
                "creator": me, "post": {}, "community": {},
                "counts": {"comment_id": cid, "score": 1, "upvotes": 1, "downvotes": 0,
                           "published": iso(0), "child_count": 0},
                "creator_banned_from_community": False, "banned_from_community": False,
                "creator_is_moderator": False, "creator_is_admin": False,
                "subscribed": "NotSubscribed", "saved": False, "creator_blocked": False,
            }
            with LOCK:
                COMMENTS.setdefault(pid, []).append(c)
                post["counts"]["comments"] += 1
                user.comment_votes[cid] = 0
            return self.send_json(200, {"comment_view": view_comment(c, user), "recipient_ids": []})

        if path in ("/api/v3/comment", "/api/v3/comment/delete"):
            comment = find_comment(int(body.get("comment_id", 0)))
            if not comment:
                return self.send_json(404, {"error": "couldnt_find_comment"})
            if comment["creator"]["id"] != ACCOUNTS[user.name][2]:
                return self.send_json(400, {"error": "no_comment_edit_allowed"})
            if path.endswith("delete"):
                comment["comment"]["deleted"] = bool(body.get("deleted"))
            else:
                comment["comment"]["content"] = body.get("content", "")
                comment["comment"]["updated"] = iso(0)
            return self.send_json(200, {"comment_view": view_comment(comment, user), "recipient_ids": []})

        if path == "/api/v3/post" and self.command == "POST":
            cid = int(body.get("community_id", 0))
            if not any(c[0] == cid for c in COMMUNITIES):
                return self.send_json(404, {"error": "couldnt_find_community"})
            if not body.get("name", "").strip():
                return self.send_json(400, {"error": "invalid_post_title"})
            pid = new_id("post")
            me = my_user(user)["local_user_view"]["person"]
            url = body.get("url")
            p = {
                "post": {"id": pid, "name": body["name"], "url": url, "body": body.get("body"),
                         "thumbnail_url": url if url and "/pictrs/image/" in url else None,
                         "creator_id": me["id"], "community_id": cid, "removed": False, "locked": False,
                         "published": iso(0), "deleted": False, "nsfw": bool(body.get("nsfw")),
                         "ap_id": f"https://{HOST}/post/{pid}", "local": True, "language_id": 0,
                         "featured_community": False, "featured_local": False},
                "creator": me, "community": community(cid),
                "creator_banned_from_community": False, "banned_from_community": False,
                "creator_is_moderator": False, "creator_is_admin": False,
                "counts": {"post_id": pid, "comments": 0, "score": 1, "upvotes": 1, "downvotes": 0,
                           "published": iso(0), "newest_comment_time": iso(0)},
                "subscribed": "NotSubscribed", "saved": False, "read": False, "hidden": False,
                "creator_blocked": False, "unread_comments": 0,
            }
            with LOCK:
                POSTS.insert(1, p)
            return self.send_json(200, {"post_view": view_post(p, user)})

        if path in ("/api/v3/post", "/api/v3/post/delete"):
            post = find_post(int(body.get("post_id", 0)))
            if not post:
                return self.send_json(404, {"error": "couldnt_find_post"})
            if post["creator"]["id"] != ACCOUNTS[user.name][2]:
                return self.send_json(400, {"error": "no_post_edit_allowed"})
            if path.endswith("delete"):
                post["post"]["deleted"] = bool(body.get("deleted"))
                if post["post"]["deleted"]:
                    POSTS.remove(post)
            else:
                for key in ("name", "url", "body", "nsfw"):
                    if key in body:
                        post["post"][key] = body[key]
                if post["post"].get("url") and "/pictrs/image/" in post["post"]["url"]:
                    post["post"]["thumbnail_url"] = post["post"]["url"]
            return self.send_json(200, {"post_view": view_post(post, user)})

        if path == "/api/v3/community/follow":
            cid = int(body.get("community_id", 0))
            if not any(c[0] == cid for c in COMMUNITIES):
                return self.send_json(404, {"error": "couldnt_find_community"})
            with LOCK:
                if body.get("follow"):
                    user.follows.add(cid)
                else:
                    user.follows.discard(cid)
            return self.send_json(200, {"community_view": view_community(cid, user),
                                        "discussion_languages": []})

        if path in ("/api/v3/post/mark_as_read", "/api/v3/post/hide"):
            ids = body.get("post_ids") or ([body["post_id"]] if "post_id" in body else [])
            flag = body.get("read") if path.endswith("read") else body.get("hide")
            target = user.read if path.endswith("read") else user.hidden
            with LOCK:
                for pid in ids:
                    (target.add if flag else target.discard)(int(pid))
            return self.send_json(200, {"success": True})

        self.send_json(404, {"error": "unknown_endpoint"})

    def do_GET(self):
        url = urlparse(self.path)
        q = {k: v[0] for k, v in parse_qs(url.query).items()}
        path = url.path
        user = None
        if path.startswith("/api/"):
            user = self.auth_user()
            if user == "invalid":
                return self.send_json(401, {"error": "incorrect_login"})

        if path.startswith("/articles/"):
            # A web page with menus, ads and comments around the article.
            fixture = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "fixtures", "article.html")
            with open(fixture, "rb") as f:
                data = f.read()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        if path.startswith("/img/"):
            data, ctype = make_image("sunset.jpeg", None, None)
            self.send_response(200)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return

        if path.startswith("/pictrs/image/"):
            name = path.rsplit("/", 1)[1]
            if name in UPLOADS:
                data, ctype = UPLOADS[name]
                size = int(q["thumbnail"]) if q.get("thumbnail", "").isdigit() else None
                if size or q.get("format"):
                    from PIL import Image
                    img = Image.open(io.BytesIO(data))
                    if size:
                        img.thumbnail((size, size))
                    out = io.BytesIO()
                    img.convert("RGB").save(out, "JPEG", quality=85)
                    data, ctype = out.getvalue(), "image/jpeg"
                self.send_response(200)
                self.send_header("Content-Type", ctype)
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)
                return
            if name not in IMAGES:
                return self.send_json(404, {"error": "not_found"})
            size = int(q["thumbnail"]) if q.get("thumbnail", "").isdigit() else None
            data, ctype = make_image(name, q.get("format"), size)
            self.send_response(200)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return

        if path == "/api/v3/site":
            site = dict(SITE)
            if user:
                site["my_user"] = my_user(user)
            return self.send_json(200, site)

        if path in ("/api/v3/user/replies", "/api/v3/user/mention", "/api/v3/private_message/list",
                    "/api/v3/user/unread_count"):
            if not user:
                return self.send_json(400, {"error": "not_logged_in"})
            me_id = ACCOUNTS[user.name][2]
            me = account_person(user.name)
            unread_only = q.get("unread_only") == "true"
            if path == "/api/v3/user/unread_count":
                return self.send_json(200, {
                    "replies": sum(1 for r in REPLIES if r["recipient_id"] == me_id and not r["read"]),
                    "mentions": sum(1 for r in MENTIONS if r["recipient_id"] == me_id and not r["read"]),
                    "private_messages": sum(1 for m in MESSAGES if m["recipient"]["id"] == me_id and not m["read"])})
            if path == "/api/v3/private_message/list":
                msgs = [m for m in MESSAGES if me_id in (m["creator"]["id"], m["recipient"]["id"])]
                if unread_only:
                    msgs = [m for m in msgs if m["recipient"]["id"] == me_id and not m["read"]]
                msgs = sorted(msgs, key=lambda m: m["published"], reverse=True)
                return self.send_json(200, {"private_messages": [message_view(m) for m in page_of(msgs, q)]})
            is_reply = path.endswith("replies")
            records = [r for r in (REPLIES if is_reply else MENTIONS)
                       if r["recipient_id"] == me_id and (not unread_only or not r["read"])]
            records = sorted(records, key=lambda r: r["published"], reverse=True)
            out = []
            for r in page_of(records, q):
                v = full_comment(find_comment(r["comment_id"]), user)
                v["comment_reply" if is_reply else "person_mention"] = dict(r)
                v["recipient"] = me
                out.append(v)
            return self.send_json(200, {"replies" if is_reply else "mentions": out})

        if path == "/api/v3/search":
            words = q.get("q", "").lower().split()
            kind = q.get("type_", "All")
            limit = int(q.get("limit", 20))

            def hit(*texts):
                text = " ".join(t or "" for t in texts).lower()
                return words and all(w in text for w in words)
            out = {"type_": kind, "posts": [], "comments": [], "communities": [], "users": []}
            cid_filter = int(q["community_id"]) if q.get("community_id") else None
            if kind in ("Posts", "All"):
                found = [p for p in POSTS if hit(p["post"]["name"], p["post"]["body"])
                         and (cid_filter is None or p["community"]["id"] == cid_filter)
                         and not is_blocked(user, p)]
                found = sorted(found, key=lambda p: p["counts"]["score"], reverse=True)
                out["posts"] = [view_post(p, user) for p in page_of(found, q)]
            if kind in ("Comments", "All"):
                found = [c for cs in COMMENTS.values() for c in cs if hit(c["comment"]["content"])
                         and (cid_filter is None or find_post(c["comment"]["post_id"])["community"]["id"] == cid_filter)]
                out["comments"] = [full_comment(c, user) for c in page_of(found, q)]
            if kind in ("Communities", "All"):
                found = [c[0] for c in COMMUNITIES if hit(c[1], c[2])]
                out["communities"] = [view_community(cid, user) for cid in page_of(found, q)]
            if kind in ("Users", "All"):
                people = [find_person(100 + i) for i in range(len(USERS))] + [account_person(n) for n in ACCOUNTS]
                found = [p for p in people if hit(p["name"])]
                out["users"] = [{"person": p, "counts": {"post_count": 0, "comment_count": 0}}
                                for p in page_of(found, q)]
            return self.send_json(200, out)

        if path == "/api/v3/user":
            target = None
            if q.get("person_id"):
                target = find_person(int(q["person_id"]))
            elif q.get("username"):
                name = q["username"].split("@")[0]
                target = account_person(name) if name in ACCOUNTS else (
                    person(USERS.index(name)) if name in USERS else None)
            if not target:
                return self.send_json(404, {"error": "couldnt_find_person"})
            tid = target["id"]
            posts = [p for p in POSTS if p["creator"]["id"] == tid and not p["post"]["deleted"]]
            posts = sorted(posts, key=lambda p: p["post"]["published"], reverse=True)
            comments = [c for cs in COMMENTS.values() for c in cs if c["creator"]["id"] == tid]
            comments = sorted(comments, key=lambda c: c["comment"]["published"], reverse=True)
            info = dict(target)
            info["bio"] = target.get("bio") or BIOS.get(tid)
            return self.send_json(200, {
                "person_view": {"person": info, "counts": {"person_id": tid, "post_count": len(posts),
                                                           "comment_count": len(comments)}},
                "posts": [view_post(p, user) for p in page_of(posts, q)],
                "comments": [full_comment(c, user) for c in page_of(comments, q)],
                "moderates": [{"community": community(cid), "moderator": target}
                              for cid, mods in MODERATORS.items() if tid - 100 in mods],
            })

        if path == "/api/v3/community":
            cid = int(q["id"]) if q.get("id") else next(
                (c[0] for c in COMMUNITIES if c[1] == q.get("name", "").split("@")[0]), 0)
            if not any(c[0] == cid for c in COMMUNITIES):
                return self.send_json(404, {"error": "couldnt_find_community"})
            return self.send_json(200, {
                "community_view": view_community(cid, user),
                "moderators": [{"community": community(cid), "moderator": person(i)}
                               for i in MODERATORS.get(cid, [])],
                "discussion_languages": []})

        if path == "/api/v3/community/list":
            if q.get("type_") == "Subscribed":
                if not user:
                    return self.send_json(400, {"error": "not_logged_in"})
                ids = sorted(user.follows)
            else:
                ids = [c[0] for c in COMMUNITIES]
            limit = int(q.get("limit", 20))
            page = int(q.get("page", 1))
            ids = ids[(page - 1) * limit: page * limit]
            return self.send_json(200, {"communities": [view_community(cid, user) for cid in ids]})

        if path == "/api/v3/post/list":
            posts = POSTS
            if "community_id" in q:
                posts = [p for p in posts if p["community"]["id"] == int(q["community_id"])]
            elif q.get("type_") == "Local":
                posts = [p for p in posts if p["community"]["local"]]
            elif q.get("type_") == "Subscribed":
                if not user:
                    return self.send_json(400, {"error": "not_logged_in"})
                posts = [p for p in posts if p["community"]["id"] in user.follows]
            if q.get("saved_only") == "true":
                if not user:
                    return self.send_json(400, {"error": "not_logged_in"})
                posts = [p for p in POSTS if p["post"]["id"] in user.saved_posts]
            if user:
                posts = [p for p in posts if p["post"]["id"] not in user.hidden and not is_blocked(user, p)]
            posts = [view_post(p, user) for p in sort_posts(posts, q.get("sort", "Hot"))]
            limit = int(q.get("limit", 20))
            start = int(q["page_cursor"][2:]) if q.get("page_cursor", "").startswith("Pa") else 0
            page = posts[start:start + limit]
            next_page = f"Pa{start + limit}" if start + limit < len(posts) else None
            return self.send_json(200, {"posts": page, "next_page": next_page})

        if path == "/api/v3/post":
            pid = int(q.get("id", 0))
            post = next((p for p in POSTS if p["post"]["id"] == pid), None)
            if not post:
                return self.send_json(404, {"error": "couldnt_find_post"})
            return self.send_json(200, {"post_view": view_post(post, user),
                                        "community_view": view_community(post["community"]["id"], user),
                                        "moderators": [], "cross_posts": []})

        if path == "/api/v3/comment/list":
            max_depth = int(q.get("max_depth", 8))
            limit = int(q.get("limit", 50))
            page = int(q.get("page", 1))
            if "parent_id" in q:
                parent = int(q["parent_id"])
                everything = [c for cs in COMMENTS.values() for c in cs]
                parent_c = next((c for c in everything if c["comment"]["id"] == parent), None)
                if not parent_c:
                    return self.send_json(404, {"error": "couldnt_find_comment"})
                base = parent_c["comment"]["path"]
                base_depth = depth_of(base)
                result = [c for c in COMMENTS[parent_c["comment"]["post_id"]]
                          if c["comment"]["path"].startswith(base + ".") or c["comment"]["path"] == base]
                result = [c for c in result if depth_of(c["comment"]["path"]) - base_depth <= max_depth]
                return self.send_json(200, {"comments": [view_comment(c, user) for c in result]})
            pid = int(q.get("post_id", 0))
            all_comments = COMMENTS.get(pid, [])
            roots = [c for c in all_comments if depth_of(c["comment"]["path"]) == 0]
            page_roots = roots[(page - 1) * limit: page * limit]
            root_ids = {str(c["comment"]["id"]) for c in page_roots}
            result = [c for c in all_comments
                      if c["comment"]["path"].split(".")[1] in root_ids
                      and depth_of(c["comment"]["path"]) < max_depth]
            return self.send_json(200, {"comments": [view_comment(c, user) for c in result]})

        self.send_json(404, {"error": "unknown_endpoint"})

    def log_message(self, fmt, *args):
        print("mock-lemmy:", fmt % args)


seed_inbox()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--port", type=int, default=8536)
    args = parser.parse_args()
    print(f"Mock Lemmy on http://localhost:{args.port} ({len(POSTS)} posts)")
    ThreadingHTTPServer(("127.0.0.1", args.port), Handler).serve_forever()


if __name__ == "__main__":
    main()
