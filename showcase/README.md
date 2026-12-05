# Showcase mode

OmaTeams running on a made-up company, Quarry Labs, for screenshots, banners and promo videos, with none of the operator's own chats. How it works inside the app is `context/showcase.md`.

```bash
OMATEAMS_SHOWCASE=$PWD/showcase native/build/omateams                     # the window, on the made-up company
OMATEAMS_SHOWCASE=$PWD/showcase OMATEAMS_SHOWCASE_SCENE=live native/build/omateams   # with the live scene playing
showcase/screenshots.sh                    # the five pictures of docs/screenshots/, on a hidden output
showcase/screenshots.sh /tmp/shots live:live:chats:8   # one picture of a scene: NAME:SCENE:TAB:DELAY, TAB a name (chats, activity, teams, calendar)
showcase/banners.sh                        # docs/branding/social-preview.png and linkedin.png
showcase/themes.sh                         # docs/screenshots/themes.png: the chat in five Omarchy themes, in slanted bands
```

A showcase run never touches the network, the keychain or the real message database: every request is answered from `showcase.json`, the sign-in is a session in memory, and the run works in fresh temporary folders that are removed when it ends. Its window has the app id `omateams-showcase`, so shortcuts that find OmaTeams by its class never land on it. `OMATEAMS_SHOWCASE_THEME=<an Omarchy theme>` fixes the colors (the scripts use `tokyo-night`); without it the window follows the live theme.

## Files

- `showcase.json`: the company. Times are minutes ago (`ago`) or days from today (`day`), so it always looks current.
- `avatars/<key>.jpg`: everyone's picture, illustrated portraits made with an image model (`gpt-image-2.6-flare`); none of them is a real person. The company's people are all men with American names.
- `media/`: pictures shown in messages: `onboarding-mockup.jpg` (image model), `duck.gif` (four frames from an image model, assembled), `latency.png` (drawn with ImageMagick).
- `screenshots.sh`, `banners.sh`, `themes.sh`: as above. `themes.sh` takes theme names as arguments (default Tokyo Night, Gruvbox, Everforest, Matte Black and Flexoki Light last); run it in the daytime, since past midnight the evening's messages show their dates.

## showcase.json

- `self` and `people`: `key`, `name`, `title`, `presence` (`Available`, `Busy`, `DoNotDisturb`, `Away`, `BeRightBack`, `Offline`); the avatar is `avatars/<key>.jpg` unless `avatar` names another file.
- `chats`: each has a `key` and a `kind`: `oneToOne` (with `with`), a group (the default, with `topic` and `members`) or `channel` (with `topic` as the channel's name). `pinned` and `unread` mark the row.
- `messages`, oldest first: `from` (a person's key, you by default), `ago`, `text` (Markdown, as typed in the message box; `@{key}` mentions someone), and any of `reactions` (`{"like": ["mike"]}`, Teams' reaction keys), `image` or `gif` (a file in this folder), `file` (`{"name": ...}`, a shared file), `quote` (the `ref` of an earlier message in the chat), `edited`, `ref` (a name to point at it from elsewhere) and, in a channel, `replies` (the thread, same fields).
- `teams`: `name` and the keys of its channels; the first is General.
- `activity`: the Activity feed: `type` (`mention`, `reply`, `reaction` with a `subtype`), `who`, `ref`, `ago`, `read`.
- `calendar`: `subject`, `day`, `start` and `end` (`HH:mm`), `organizer`, `chat`.
- `scenes`: named timelines, `OMATEAMS_SHOWCASE_SCENE` (default `default`). Each step has `at` (seconds after start) and one of: `open` (a chat key), `thread` (a channel post's `ref`, its thread opened beside it), `typing` (`chat`, `who`), `message` (`chat`, `from`, `text` and the message fields, `thread` for a reply), `reaction` (`ref`, `key`, `who`), `presence` (`who`, `availability`). The `live` scene is the start of a promo video: Mike types, writes, reacts and comes back online.

## Recording a video

Nothing records yet. The way to it: a headless Hyprland output as `screenshots.sh` makes, a run of a scene on it, and `wf-recorder -o <output>` for the length of the scene.
