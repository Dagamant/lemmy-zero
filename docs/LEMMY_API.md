# Lemmy API notes

References:

- API overview: <https://join-lemmy.org/docs/contributors/04-api.html>
- JS client docs (v0.19): <https://join-lemmy.org/lemmy-js-client-docs/v0.19>
- OpenAPI for the next major version: <https://join-lemmy.org/api/main>

## Versioning

Most instances run Lemmy **0.19.x**, which serves the API at `/api/v3`. Lemmy
1.0 moves to `/api/v4` with renamed fields in several responses. Lemmy Zero
targets `/api/v3` first and keeps all request/response mapping inside
`src/lemmy/` so a v4 backend can be added later. On startup the client calls
`GET /api/v3/site` and reads `version` to decide what is supported (for
example, `post/hide` needs 0.19.4+).

## Transport and auth

- HTTPS via libcurl (system library; `libcurl4` in the Debian `Depends`), JSON
  via nlohmann/json (fetched by CMake, header-only).
- Since 0.19, auth is a JWT sent as `Authorization: Bearer <jwt>`. Do not use
  the old `auth` body/query field.
- Set a descriptive `User-Agent` (e.g. `LemmyZero/0.1`), no personal data.
- Lemmy rate-limits per IP. Back off on HTTP 429 and never retry writes
  automatically.
- Every request runs on a worker thread; results are queued and run on the
  LVGL thread by `app::UiDispatcher` (LVGL itself is not thread-safe).

## Endpoints by milestone (v3)

| Milestone | Method & path | Used for |
|---|---|---|
| M1 | `GET /site` | Instance info, version, logged-in user (`my_user`) |
| M1 | `GET /post/list?type_=&sort=&page_cursor=&limit=&community_id=` | Feeds (`type_`: Subscribed, Local, All) |
| M1 | `GET /post?id=` | Post detail |
| M1 | `GET /comment/list?post_id=&sort=&max_depth=&parent_id=&page=&limit=` | Comment tree |
| M1 | `GET /community?name=` | Community header |
| M2 | `POST /user/login` | `{username_or_email, password, totp_2fa_token?}` → `{jwt}` |
| M2 | `POST /post/like`, `POST /comment/like` | `{post_id|comment_id, score: 1|0|-1}` |
| M2 | `PUT /post/save`, `PUT /comment/save` | `{…_id, save}` |
| M2 | `POST /community/follow` | `{community_id, follow}` |
| M2 | `POST /post/mark_as_read`, `POST /post/hide` | `{post_ids:[…], read|hide}` (mark_as_read also gets `post_id` for older 0.19.x) |
| M2 | `POST /user/logout` | Revokes the token on log out (best effort) |
| M2 | `GET /post/list?saved_only=true` | Saved posts feed |
| M2 | `GET /community/list?type_=Subscribed&page=&limit=50` | Subscriptions list (all pages, sorted by name in the app) |
| M3 | `POST /comment`, `PUT /comment`, `POST /comment/delete` | Reply, edit, delete |
| M3 | `POST /post`, `PUT /post`, `POST /post/delete` | Create, edit, delete posts (`{name, community_id, url?, body?, nsfw}`) |
| M3 | `POST /pictrs/image` (not under `/api/v3`) | Image upload: multipart field `images[]`, auth by `Authorization: Bearer` and `Cookie: jwt=`. Returns `{msg:"ok", files:[{file, delete_token}]}`; the image is `<instance>/pictrs/image/<file>` and is used as the post URL |
| M4 | `GET /user/replies`, `GET /user/mention`, `GET /private_message/list` | Inbox (`?sort=New&page=&limit=&unread_only=`). The message list includes sent messages; conversations filter it by the other person |
| M4 | `GET /user/unread_count`, `POST /user/mark_all_as_read` | Badge (`{replies, mentions, private_messages}`), mark everything read |
| M4 | `POST /comment/mark_as_read`, `POST /user/mention/mark_as_read`, `POST /private_message/mark_as_read` | `{comment_reply_id|person_mention_id|private_message_id, read}` |
| M4 | `GET /comment/list?parent_id=<top-level id>&max_depth=` | Single-thread view (top-level id from the comment's `path`) |
| M4 | `POST /private_message` | Send PM `{recipient_id, content}` |
| M4 | `GET /user?person_id=&sort=New&page=&limit=` | Profile, posts, comments, moderated communities |
| M4 | `GET /community?id=` | Community info and moderators |
| M5 | `GET /search?q=&type_=&sort=TopAll&listing_type=All&page=&limit=&community_id=` | Search, one type at a time (Posts, Comments, Communities, Users) |
| M5 | `POST /user/block`, `POST /community/block`, `POST /site/block` | `{person_id|community_id|instance_id, block}`. Current blocks come from `my_user` in `GET /site` (`person_blocks`, `community_blocks`, `instance_blocks`) |

All paths are relative to `https://<instance>/api/v3`.
