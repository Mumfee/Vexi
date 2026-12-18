#!/usr/bin/env python3
"""
Creates a self-contained static deploy bundle in webapp/dist/
ready for GitHub Pages, Netlify, Cloudflare Pages, or Capacitor mobile wrapping.
"""

import os
import shutil

WEBAPP_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(WEBAPP_DIR)
DIST_DIR = os.path.join(WEBAPP_DIR, "dist")


def main():
    if os.path.exists(DIST_DIR):
        shutil.rmtree(DIST_DIR)
    os.makedirs(DIST_DIR, exist_ok=True)

    # Copy webapp shell files
    for item in ("index.html", "manifest.webmanifest", "sw.js", "icon.svg", "apple-touch-icon.png", "icon-192.png", "icon-512.png"):
        src = os.path.join(WEBAPP_DIR, item)
        if os.path.exists(src):
            shutil.copy2(src, os.path.join(DIST_DIR, item))

    for folder in ("css", "js"):
        shutil.copytree(os.path.join(WEBAPP_DIR, folder), os.path.join(DIST_DIR, folder))

    # Copy shared Vexi assets (dereferencing symlinks cleanly)
    shutil.copy2(os.path.join(REPO_ROOT, "logo.png"), os.path.join(DIST_DIR, "logo.png"))
    shutil.copytree(os.path.join(REPO_ROOT, "SVGs"), os.path.join(DIST_DIR, "SVGs"), symlinks=False)
    shutil.copytree(os.path.join(REPO_ROOT, "SVGs_pngs"), os.path.join(DIST_DIR, "SVGs_pngs"), symlinks=False)

    # Prevent Jekyll processing on GitHub Pages
    open(os.path.join(DIST_DIR, ".nojekyll"), "w").close()

    print(f"Built standalone Vexi Web App bundle at: {DIST_DIR}")


if __name__ == "__main__":
    main()
