#!/usr/bin/env python3
"""Small self-check for the portable-parity release."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
LINUX = (ROOT / "src" / "main.c").read_text(errors="ignore")
WINDOWS = (ROOT / "windows" / "quiet_win.cpp").read_text(errors="ignore")
SPEC = (ROOT / "PORTABLE.md").read_text(errors="ignore")

KEYS = ["search=", "home=", "theme=", "accent=", "sidebar=", "sidebarwidth",
        "corners", "compact", "block", "httpsfirst", "crosssite", "restore",
        "updatefilters", "intro="]
SPEC_KEYS = [key.rstrip("=") for key in KEYS]
FILES = ["history.tsv", "bookmarks.tsv", "downloads.tsv", "session.tsv",
         "filters.txt", "rules.txt", "scripts.js", "allow.tsv", "bangs.tsv"]
PROVIDERS = ["google", "ddg", "bing", "brave"]
ACTIONS = [
    "new tab", "close tab", "reopen", "focus address", "reload", "back",
    "forward", "find", "bookmark", "history", "downloads", "reading mode",
    "hide element", "split view", "settings", "recent tab", "copy URL",
    "paste and go", "bangs",
]
INTRO = ["welcome to quiet", "ctrl+t", "ctrl+shift+t", "ctrl+,"]
APPEARANCE = ["dark", "accent", "compact layout", "corner radius"]

errors = []
for label, source in (("Linux", LINUX), ("Windows", WINDOWS)):
    for item in KEYS + FILES + ACTIONS + PROVIDERS + INTRO + APPEARANCE:
        if item.lower() not in source.lower():
            errors.append(f"{label}: missing {item}")
    if len(source) > 120_000:
        errors.append(f"{label}: source too large ({len(source)} bytes)")

for item in SPEC_KEYS + FILES + ACTIONS + PROVIDERS + INTRO + APPEARANCE + ["first boot", "helium"]:
    if item.lower() not in SPEC.lower():
        errors.append(f"PORTABLE.md: missing {item}")

for asset in sorted((ROOT / "dist").glob("*")):
    if asset.is_file() and asset.stat().st_size > 10 * 1024 * 1024:
        errors.append(f"{asset.name} exceeds 10 MB")

if errors:
    print("\n".join(errors))
    sys.exit(1)
print("portable parity self-check passed")
