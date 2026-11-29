# Quiet

A small, quiet browser: tabs down the left, one address field, the page.
Quiet is a fork of **Search** by **Office Commun** (MIT). See [NOTICE.md](NOTICE.md).

Status: **v0.2.4 portable parity: local settings, privacy blocking, history, bookmarks, downloads, find, reading mode, hide-element, split view and full keybinds on Linux and Windows. First boot opens a short welcome page with the binds and a few choices. Small Helium-like appearance pass: dark or light theme, five accent colors, a customizable tab sidebar (side and width), corner radius and compact layout. Address bar bangs, recent-tab switching, copy URL and paste-and-go. No telemetry.**

## What works
- Tabs in a side column (left or right), session restore and reopen-closed-tab;
  Ctrl+Tab jumps to the recent tab
- One address field: URL, search (Google, DuckDuckGo, Bing, Brave) or bang
  shortcuts (!w, !yt, !gh and custom entries in `bangs.tsv`); bare domains use
  HTTPS first and `localhost` works; Ctrl+Shift+C copies the page URL and
  Ctrl+Shift+V opens the copied link
- Local history, bookmarks and downloads
- Find in page, reading mode, hide-element and split view
- Ads/trackers blocked by compact rules generated daily from uBlock Origin,
  EasyPrivacy and Privacy Badger repos; verified HTTPS updates, custom rules,
  user scripts and per-site allow entries
- HTTPS-first and third-party cookies blocked; no telemetry
- Full keyboard map in [PORTABLE.md](PORTABLE.md)

## What is not here yet
macOS-only features (keychain, passkeys, Touch ID, iCloud sync, Handoff),
Safari/Chrome extension binaries and signed auto-update. See
[PORTING.md](PORTING.md) and [PORTABLE.md](PORTABLE.md).

## Build (Linux)

Needs GTK 4, WebKitGTK 6.0, meson, ninja, and a C compiler.

On Ubuntu/Debian:
```
sudo apt install libgtk-4-dev libwebkitgtk-6.0-dev meson ninja-build build-essential
```

Then:
```
meson setup build
ninja -C build
./build/quiet
```

## License
MIT. Copyright notices for the original Search (Office Commun) and for Quiet
contributors are kept in [LICENSE](LICENSE). The original license text is in
[LICENSE.original](LICENSE.original).

## Windows
See [windows/README.md](windows/README.md). The Windows version uses WebView2
(Chromium) instead of WebKit, so pages can differ slightly from the Linux build.
