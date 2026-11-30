#!/usr/bin/env python3
"""
Download the Barcelona Pavilion PBRT-v4 scene assets (and the referenced tree
files in ../landscape/) from https://github.com/mmp/pbrt-v4-scenes.

Model credit: Hamza Cheggour (CC-BY), distributed via PBRT-v4 Scene Collection.
"""
import concurrent.futures
import json
import os
import re
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ASSETS_DIR = ROOT / "assets"
RAW_BASE = "https://raw.githubusercontent.com/mmp/pbrt-v4-scenes/master"
API_BASE = "https://api.github.com/repos/mmp/pbrt-v4-scenes/contents"


def fetch_json(url: str):
    req = urllib.request.Request(url, headers={"User-Agent": "pavilion-downloader"})
    with urllib.request.urlopen(req, timeout=30) as resp:
        return json.loads(resp.read().decode("utf-8"))


def list_github_dir(repo_path: str):
    items = fetch_json(f"{API_BASE}/{repo_path}")
    files = []
    for item in items:
        if item["type"] == "file":
            files.append((item["path"], item["download_url"], item["size"]))
        elif item["type"] == "dir":
            files.extend(list_github_dir(item["path"]))
    return files


def download_one(task):
    rel_path, url, expected_size = task
    dst = ASSETS_DIR / rel_path
    dst.parent.mkdir(parents=True, exist_ok=True)
    if dst.exists() and (expected_size is None or dst.stat().st_size == expected_size):
        return f"SKIP {rel_path}"
    req = urllib.request.Request(url, headers={"User-Agent": "pavilion-downloader"})
    with urllib.request.urlopen(req, timeout=120) as resp:
        data = resp.read()
    dst.write_bytes(data)
    return f"OK   {rel_path} ({len(data)} bytes)"


def main():
    print("Listing barcelona-pavilion files from mmp/pbrt-v4-scenes...")
    tasks = list_github_dir("barcelona-pavilion")
    print(f"Found {len(tasks)} files in barcelona-pavilion/")

    # Download core barcelona-pavilion files first so we can inspect geometry.pbrt
    with concurrent.futures.ThreadPoolExecutor(max_workers=12) as pool:
        for i, msg in enumerate(pool.map(download_one, tasks), 1):
            if msg.startswith("OK") or i % 30 == 0 or i == len(tasks):
                print(f"[{i}/{len(tasks)}] {msg}")

    # Parse ../landscape/ references from geometry.pbrt
    geom_pbrt = (ASSETS_DIR / "barcelona-pavilion" / "geometry.pbrt").read_text()
    refs = sorted(set(re.findall(r'"\.\./(landscape/[^"]+)"', geom_pbrt)))
    print(f"Found {len(refs)} referenced ../landscape/ assets in geometry.pbrt")

    landscape_tasks = [(r, f"{RAW_BASE}/{r}", None) for r in refs]
    with concurrent.futures.ThreadPoolExecutor(max_workers=12) as pool:
        for i, msg in enumerate(pool.map(download_one, landscape_tasks), 1):
            print(f"[landscape {i}/{len(landscape_tasks)}] {msg}")

    # Compute total size
    total = sum(p.stat().st_size for p in ASSETS_DIR.rglob("*") if p.is_file() and "cache" not in p.parts)
    print(f"Done! Total downloaded asset size: {total / (1024*1024):.2f} MB")


if __name__ == "__main__":
    main()
