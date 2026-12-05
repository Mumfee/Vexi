#!/usr/bin/env bash
set -e

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

echo "=== Building Flatpak for Vexi ==="

APP_ID="io.github.mumfee.Vexi"
BUILD_DIR="build-flatpak"
REPO_DIR="flatpak-repo"
OUT_BUNDLE="releases/Linux/vexi.flatpak"

rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR" releases/Linux

echo "==> Initializing Flatpak build directory..."
flatpak build-init "$BUILD_DIR" "$APP_ID" org.gnome.Sdk org.gnome.Platform 50

echo "==> Compiling and installing Vexi inside Flatpak SDK..."
flatpak run --filesystem=host --command=bash org.gnome.Sdk//50 -c \
    "cd '$REPO_ROOT' && make clean && make && make install PREFIX='$REPO_ROOT/$BUILD_DIR/files'"

echo "==> Finishing Flatpak sandbox configuration..."
flatpak build-finish "$BUILD_DIR" \
    --command=vexi \
    --share=ipc \
    --socket=wayland \
    --socket=fallback-x11 \
    --device=dri

echo "==> Exporting to local OSTree repository..."
mkdir -p "$REPO_DIR"
flatpak build-export "$REPO_DIR" "$BUILD_DIR"

echo "==> Creating standalone Flatpak bundle: $OUT_BUNDLE..."
flatpak build-bundle "$REPO_DIR" "$OUT_BUNDLE" "$APP_ID" master

echo "==> Flatpak bundle built successfully!"
ls -lh "$OUT_BUNDLE"
