# Porting notes

## Where the original is
Source: https://github.com/driceroland/Search (MIT). Version 1.0.22. The source
is Swift (SwiftUI, AppKit, WKWebView) in Sources/Search, about 134k lines in
391 files. Roughly 285 of those files depend on Apple frameworks, so a port
rewrites the platform and UI layers and does not recompile the code.

## Plan
1. **Linux, GTK4 + WebKitGTK 6** (same WebKit engine as the original):
   - [x] tabs, address field, navigation, session restore, reopen closed tab
   - [x] ad and tracker blocking via WebKitGTK content filters and daily verified rules
   - [x] bookmarks, history, downloads and settings as small TSV/config files in
         $XDG_CONFIG_HOME/quiet
   - [x] find, reading mode, hide-element and split view
   - [ ] passwords: libsecret (GNOME Keyring / KWallet)
   - [ ] dark and light theme
   - [ ] packaging: Flatpak first, then .deb
2. **Windows** (source in windows/): Win32 with WebView2. Pages render with Chromium, not WebKit, so the two builds can differ slightly.
   - [x] tabs, address field, navigation, session restore, full shortcuts
   - [x] compile x86_64 in CI
   - [ ] manual runtime test on Windows 10 and 11
   - [x] ad and tracker blocking via WebView2 request filters and daily verified rules
   - [x] find, reading mode, hide-element and split view
   - [ ] installer (MSIX or Inno Setup)
3. **Parity.** "As good as the original" means the features above, not every
   line of the Swift code. Some of the original's features (its keychain
   integration, Safari-style passwords, passkeys, extension shims for Chrome
   APIs) are macOS-specific and need Linux or Windows equivalents or should
   be dropped.

## Not planned
- Recreating the signed macOS binary or shipping Office Commun's icon,
  name, or signature.
- Telemetry, accounts, or sync. These match the original's no-telemetry stance.

## Why it can be light
Like the original, Quiet uses the system's WebKit rather than bundling
Chromium, so the app itself stays small. The browser engine is shared with
the operating system.
