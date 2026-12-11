#!/usr/bin/env python3
"""
Zero-dependency local & LAN dev server for Vexi Web App.
Serves webapp/ at '/' and maps /SVGs/, /SVGs_pngs/, and /logo.png directly
from the parent repository without duplicating assets.

Usage:
  python3 webapp/serve.py              # http://localhost:8080
  python3 webapp/serve.py --lan        # Also accessible from your phone on Wi-Fi
  python3 webapp/serve.py --port 3000  # Custom port
"""

import argparse
import http.server
import os
import posixpath
import socket
import urllib.parse

WEBAPP_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(WEBAPP_DIR)

SHARED_PREFIXES = ("/SVGs/", "/SVGs_pngs/", "/logo.png")


class VexiHandler(http.server.SimpleHTTPRequestHandler):
    def translate_path(self, path):
        parsed = urllib.parse.urlsplit(path).path
        clean = posixpath.normpath(urllib.parse.unquote(parsed))

        for prefix in SHARED_PREFIXES:
            if clean == prefix.rstrip("/") or clean.startswith(prefix):
                rel = clean.lstrip("/")
                return os.path.join(REPO_ROOT, *rel.split("/"))

        rel = clean.lstrip("/")
        return os.path.join(WEBAPP_DIR, *rel.split("/")) if rel else WEBAPP_DIR

    def end_headers(self):
        # Allow Service Worker & clean caching behavior locally
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()


def get_lan_ip():
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except Exception:
        return "127.0.0.1"


def main():
    parser = argparse.ArgumentParser(description="Serve Vexi Web App locally or on LAN")
    parser.add_argument("--port", type=int, default=8080, help="Port to listen on (default: 8080)")
    parser.add_argument("--lan", action="store_true", help="Bind to 0.0.0.0 so phones on Wi-Fi can connect")
    args = parser.parse_args()

    host = "0.0.0.0" if args.lan else "127.0.0.1"
    server = http.server.ThreadingHTTPServer((host, args.port), VexiHandler)
    print(f"Vexi Web App running at:")
    print(f"  Local: http://localhost:{args.port}/")
    if args.lan:
        print(f"  Phone (same Wi-Fi): http://{get_lan_ip()}:{args.port}/")
    print("Press Ctrl+C to stop.")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopped.")


if __name__ == "__main__":
    main()
