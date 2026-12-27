# Messages for Mavernix

A Discord client drawn like the OS X 10.9 Mavericks Messages app. It's native
C++/Qt Widgets (no browser engine, no Electron): everything in the
conversation is painted directly and each message is laid out once, so it
stays quick with long histories.

| Conversation | Servers, with People open | Dark |
|---|---|---|
| ![light](docs/light.png) | ![servers](docs/servers.png) | ![dark](docs/dark.png) |

> **Read this first.** Messages signs in as *your own* Discord account, the
> way a browser does. Discord's Terms of Service don't allow third-party
> clients on user accounts ("self-bots"), and Discord can lock or close an
> account it catches using one. You use this at your own risk. Your token is
> kept only on your computer, in `~/.config/Mavernix/Messages.conf`
> (readable only by you).

## Build and run

You need Qt 6 (Widgets, Network, WebSockets) and CMake. Colour emoji need an
emoji font.

```bash
sudo apt install build-essential cmake qt6-base-dev qt6-websockets-dev fonts-noto-color-emoji
```

```bash
cmake -S mavernix-messages -B mavernix-messages/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
```

```bash
cmake --build mavernix-messages/build -j
```

```bash
mavernix-messages/build/mavernix-messages
```

To install it with a launcher in the app grid:

```bash
sudo cmake --install mavernix-messages/build
```

Try it without an account (sample people and servers; they answer you):

```bash
mavernix-messages/build/mavernix-messages --demo
```

## Prebuilt package

`sh mavernix-messages/packaging/make-tarball.sh` makes `mavernix-messages.tar.gz`
(the program, its source and `install.sh`). To install from it:

```bash
tar xzf mavernix-messages.tar.gz && cd mavernix-messages && sh install.sh
```

It uses the prebuilt program when it runs on your system and builds from the
included source when it doesn't. `sh install.sh --uninstall` removes it.

## Signing in

Sign in with your email and password (and your 2FA code if you use one), or
click **Use Token** and paste your account token. Discord often asks for a
captcha on password sign-ins from a new place; Messages can't show captchas,
so use the token then.

## What it does

**Looks like Messages**

- One title bar and toolbar band with the traffic lights, the search field and
  New Message button over the sidebar, and a "To:" token for the conversation.
- The sidebar's **Messages / Servers** switch: Messages lists your DMs and
  group DMs (picture, name, time, two lines of the last message, blue unread
  dot, green/yellow/red status dot); Servers lists your servers in your
  folders, and opening one shows its channels by category, with threads under
  their channel.
- Glossy bubbles with tails and a picture beside every message. Yours are
  Messages blue; everyone else gets **their own colour** (View ▸ Bubble
  Colours: a colour per person, their Discord role colour, or classic grey).
- The typing "…" bubble, "Delivered" under your last message, red "!" and
  "Not Delivered" with click-to-retry when a send fails, big emoji-only
  messages without a bubble.
- Light and dark appearance (follows the desktop, or pick one).

**Discord features**

- Send, edit (or ↑ in an empty field), delete, reply (with the @ on or off),
  messages over 2000 characters split automatically.
- Markdown: bold, italics, underline, strikethrough, spoilers (click to show),
  inline code and code blocks, quotes, headings, lists, masked links,
  timestamps, @user/@role/#channel mentions, custom emoji.
- Attachments: drag files onto the window, paste a picture, or use the
  paperclip; pictures and video thumbnails inline, files as cards; a viewer
  for full-size pictures; Save Image As.
- Link previews (embeds), stickers, polls (shown as text), bot "used /command"
  lines, system messages (joins, pins, calls, boosts, threads…).
- Reactions: click to add or remove, Add Reaction menu, and an emoji picker
  with your servers' custom emoji.
- `@`, `#` and `:` completion in the message field.
- Threads: open them from the channel list or a message, create one from a
  message or File ▸ New Thread.
- Pins (the pin button), message search (type in the search field and press
  Return), Jump to a message from a reply, a pin, a search hit or a message
  link.
- Unread dots, mention badges, a "New Messages" line, mark as read / unread,
  mute and unmute conversations, channels and servers.
- People drawer: the server's member list by role with status and activity, or
  the people in a DM. Click anyone for their profile card (roles, bio, mutual
  servers, Message, Add Buddy, Block).
- Buddies window (friends online/offline, requests to accept or ignore, add a
  buddy by username), New Message to anyone, your status (Available, Away, Do
  Not Disturb, Invisible), join a server by invite, leave a server.
- Desktop notifications for DMs and mentions (click to open), with the
  desktop's message sounds; Do Not Disturb silences them.
- Keyboard: Return sends, Shift+Return for a new line, Ctrl+K to jump to a
  conversation, Alt+↑/↓ to move between conversations, Ctrl+1/2 for Messages /
  Servers, Ctrl+B/I/U/E to format (Help ▸ Keyboard Shortcuts lists them all).

**Not done**

- Voice and video calls, screen sharing, Go Live, Stage audio (voice channels
  show their text chat only).
- Server administration (roles, channel settings, bans), Nitro, the shop,
  activities, forum post lists (forum threads you're in still show).
- Animated GIFs and emoji show their first frame; videos and voice messages
  open in your browser or player.
- Captchas, and QR-code sign in.

## Options

```
--demo               sample data, no account
--light / --dark     appearance for this run
--no-shadow          square window without a shadow (no compositor)
--system-titlebar    let the window manager draw the title bar
--open <channel id>  open a conversation
```

`MESSAGES_DEBUG=1` prints gateway traffic. If you're behind a proxy, Qt reads
`http_proxy`.

The menus (Messages, File, Edit, View, Buddies, Format, Window, Help) go to the
desktop's global menu bar; without one, right-click the title bar for them.
