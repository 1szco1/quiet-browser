# Quiet

A small, quiet browser: tabs down the left, one address field, the page.
Quiet is a fork of **Search** by **Office Commun** (MIT). See [NOTICE.md](NOTICE.md).

Status: **v0.1, early prototype. Linux build tested; Windows build in windows/ (source written, not yet compiled).**

## What works in 0.1
- Tabs in a left column, each page in its own WebKit view (created lazily)
- One address field: type a URL, or type words to search DuckDuckGo
- Back, forward, reload
- Ctrl+T new tab, Ctrl+W close tab, Ctrl+L focus the address field

## What is not here yet
Quiet 0.1 is a skeleton. The original Search has more, and none of this is in yet:
ad and tracker blocking, bookmarks, history, session restore, password
handling, reading mode, hide-element, picture-in-picture, split view,
extensions, settings, and auto-update. See [PORTING.md](PORTING.md).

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
