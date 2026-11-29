# Portable parity target

Quiet implements the portable part of Search's feature set on Linux and Windows.
macOS-only features (keychain, passkeys, Touch ID, iCloud sync, Handoff,
Safari/Chrome extensions) are out of scope. The app bundle stays under 10 MB,
uses only the system web engine, and sends no telemetry.

## Features

- Tabs down the left or right; new, select, close, reopen closed; Ctrl+Tab jumps
  to the recent tab (most recently used)
- Session restore of open tabs
- Address field: URL, web search, or bang shortcut (!w, !yt, !gh, and custom
  entries in `bangs.tsv`). Bare domains use HTTPS first; `localhost` works too.
- Ctrl+Shift+C: copy URL. Ctrl+Shift+V: paste and go (open the copied link)
- Back, forward, reload
- History, bookmarks and downloads, kept locally as TSV files
- Find in page
- Reading mode and hide-element
- Split view
- Settings dialog
- Privacy by default: block ads and trackers, try HTTPS first, block
  third-party cookies. All three are settings.
- The blocker uses compact host rules generated daily from maintained open-source
  repos: uBlock Origin uAssets, EasyPrivacy and EFF Privacy Badger. A GitHub
  Actions job refreshes `filters/filters.txt` and `filters/manifest.json` every
  day; Quiet checks once per day, verifies the SHA-256 in the manifest, caches
  the list locally and falls back to the shipped snapshot when offline.
- Safari extensions are macOS/iOS only and WebView2 has no extension runtime,
  so Quiet uses the equivalent open hooks that do exist: WebKitGTK content
  filters and user scripts on Linux, WebResourceRequested and
  AddScriptToExecuteOnDocumentCreated on Windows. Users can add custom rules,
  user scripts and per-site allow entries. This keeps the app small and cross
  platform; Safari/Chrome extension binaries are not supported.
- Search provider choices include Google, DuckDuckGo, Bing and Brave.

## Settings

Stored as `key=value` lines in `quiet.cfg`:

| key | default | meaning |
| --- | --- | --- |
| `search` | DuckDuckGo | `google`, `ddg`, `bing`, `brave`, or a template with `{q}` |
| `home` | `about:blank` | page for a new tab |
| `theme` | `dark` | `dark` or `light` window theme |
| `accent` | `blue` | `blue`, `purple`, `green`, `orange` or `pink` |
| `sidebar` | `left` | `left` or `right` tab sidebar |
| `sidebarwidth` | `180` | sidebar width in pixels, 120 to 360 |
| `corners` | `10` | corner radius, 0 to 24 (Windows uses round or square) |
| `compact` | `1` | compact header and tab sidebar |
| `block` | `1` | block ads and trackers |
| `httpsfirst` | `1` | use `https://` for bare domains |
| `crosssite` | `1` | block third-party cookies |
| `restore` | `1` | restore the previous session |
| `updatefilters` | `1` | check daily for verified filter-list updates |
| `intro` | `0` | welcome page completed; set to `1` after first boot |

On first boot, and once after upgrading from a build without `intro`, Quiet opens
a small page titled Welcome to Quiet. It shows the keyboard shortcuts and lets the user choose
the search provider, home page, theme, accent, sidebar side, width and corner
radius, compact layout, tracker blocking, HTTPS first, third-party cookies,
session restore and filter updates. Finishing it writes `quiet.cfg` with
`intro=1`, so it does not appear again. The same page is reachable later with
Ctrl+,.

Other local files: `history.tsv`, `bookmarks.tsv`, `downloads.tsv`, `session.tsv`,
`filters.txt` (verified downloaded snapshot), `rules.txt` (custom host rule per
line), `scripts.js` (user script injected at
document start) and `allow.tsv` (host + optional path prefix where blocking is
off). All are in the user's config directory
(`$XDG_CONFIG_HOME/quiet` on Linux, `%LOCALAPPDATA%\\Quiet` on Windows). Titles
and URLs are tab-separated and sanitised so one record stays on one line.

## Appearance

A small Helium-like pass is included: dark theme by default, five accent colors,
a tab sidebar that can sit left or right with an adjustable width, adjustable
corner radius, compact header, and a styled welcome title. All appearance
choices are local and need no online service.

## Keyboard

| keys | action |
| --- | --- |
| Ctrl+T | new tab |
| Ctrl+W | close tab |
| Ctrl+Shift+T | reopen closed tab |
| Ctrl+L, Alt+D | focus address field |
| Ctrl+R, F5 | reload |
| Alt+Left, Alt+Right | back, forward |
| Ctrl+F | find in page |
| Ctrl+D | add/remove bookmark for current page |
| Ctrl+H | history |
| Ctrl+Shift+B | bookmarks |
| Ctrl+J | downloads |
| Ctrl+Shift+R | reading mode |
| Ctrl+Shift+H | hide element |
| Ctrl+Shift+S | split view |
| Ctrl+, | settings |

## Rules

- Same config format and shortcut set on both platforms.
- No new runtime dependency; system WebKitGTK 6 / WebView2 only.
- No network calls except page loads, the selected search engine and the daily
  verified filter-list check.
- No telemetry, accounts or cloud sync.
