#!/usr/bin/env python3
"""Refresh Quiet's compact privacy rules from maintained open-source repos."""
import hashlib
import json
import re
import sys
import urllib.parse
import urllib.request
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "filters"
MAX_SOURCE = 8 * 1024 * 1024
MAX_RULES = 250_000
UA = {"User-Agent": "Quiet-filter-updater/1.0 (+https://github.com/1szco1/quiet-browser)"}

TEXT_SOURCES = [
    "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/filters.txt",
    "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/privacy.txt",
    "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/badware.txt",
    "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/quick-fixes.txt",
    "https://easylist.to/easylist/easyprivacy.txt",
]
PB_SEED = "https://raw.githubusercontent.com/EFForg/privacybadger/master/src/data/seed.json"
DOMAIN = re.compile(r"^(?=.{1,253}$)(?:[a-z0-9](?:[a-z0-9-]*[a-z0-9])?\.)+[a-z]{2,}$")
HOSTS = {"raw.githubusercontent.com", "easylist.to"}


def fetch(url):
    req = urllib.request.Request(url, headers=UA)
    with urllib.request.urlopen(req, timeout=60) as response:
        if response.status != 200:
            raise RuntimeError(f"{url}: HTTP {response.status}")
        if urllib.parse.urlparse(response.geturl()).hostname not in HOSTS:
            raise RuntimeError(f"{url}: redirect left the allowlist")
        data = response.read(MAX_SOURCE + 1)
    if len(data) > MAX_SOURCE:
        raise RuntimeError(f"{url}: source too large")
    return data


def clean_rule(line):
    line = line.strip()
    if not line or line[0] in "![#@|" or "##" in line or "#@#" in line:
        return None
    host = line.split("$", 1)[0].split("/", 1)[0]
    host = host.lstrip(".").rstrip("^.").lower()
    if DOMAIN.match(host):
        return host
    return None


def privacy_badger_rules(data):
    obj = json.loads(data)
    actions = obj.get("action_map", {})
    rules = []
    for domain, info in actions.items():
        host = domain.lower().rstrip(".")
        if DOMAIN.match(host) and info.get("heuristicAction") == "block":
            rules.append(host)
    return rules


def main():
    rules = []
    for url in TEXT_SOURCES:
        for line in fetch(url).decode("utf-8", "replace").splitlines():
            rule = clean_rule(line)
            if rule:
                rules.append(rule)
    rules.extend(privacy_badger_rules(fetch(PB_SEED)))

    seen = set()
    unique = []
    for rule in rules:
        if rule not in seen:
            seen.add(rule)
            unique.append(rule)
        if len(unique) >= MAX_RULES:
            break

    stamp = datetime.now(timezone.utc).replace(microsecond=0).isoformat()
    header = [
        "! Quiet privacy rules - generated from open-source filter repos.",
        f"! Updated: {stamp}",
        "! Sources: uBlockOrigin/uAssets, EasyPrivacy, EFForg/privacybadger",
        f"! Rules: {len(unique)}",
    ]
    payload = ("\n".join(header + unique) + "\n").encode("utf-8")
    if len(payload) > 4 * 1024 * 1024:
        raise RuntimeError("generated rules exceed 4 MB")

    OUT.mkdir(exist_ok=True)
    (OUT / "filters.txt").write_bytes(payload)
    manifest = {
        "updated": stamp,
        "sha256": hashlib.sha256(payload).hexdigest(),
        "bytes": len(payload),
        "rules": len(unique),
        "sources": TEXT_SOURCES + [PB_SEED],
    }
    (OUT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"wrote {len(unique)} rules, {len(payload)} bytes")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        print(f"filter update failed: {exc}", file=sys.stderr)
        sys.exit(1)
