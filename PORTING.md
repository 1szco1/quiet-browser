# Porting notes

## Where the original is
Source: https://github.com/driceroland/Search (MIT). Version 1.0.22. The source
is Swift (SwiftUI, AppKit, WKWebView) in Sources/Search, about 134k lines in
391 files. Roughly 285 of those files depend on Apple frameworks, so a port
rewrites the platform and UI layers and does not recompile the code.

## Plan
1. **Linux, GTK4 + WebKitGTK 6** (same WebKit engine as the original):
   - [x] tabs, address field, navigation, lazy tab views (v0.1)
   - [ ] ad and tracker blocking via WebKitGTK content filters
   - [ ] bookmarks, history, session restore, as small JSON files in
         $XDG_DATA_HOME/quiet
   - [ ] passwords: libsecret (GNOME Keyring / KWallet)
   - [ ] dark and light theme, reading mode, hide-element
   - [ ] packaging: Flatpak first, then .deb
2. **Windows** (source in windows/): Win32 with WebView2. Pages render with Chromium, not WebKit, so the two builds can differ slightly.
   - [x] tabs, address field, navigation, shortcuts
   - [x] compile x86_64 in CI
   - [ ] manual runtime test on Windows 10 and 11
   - [ ] ad and tracker blocking via WebView2 request filters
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
