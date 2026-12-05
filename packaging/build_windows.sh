#!/usr/bin/env bash
set -e

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

echo "=== Building Windows Release for Vexi (Installer + Portable) ==="

mkdir -p releases/Windows/staging
mkdir -p releases/Windows/Portable
mkdir -p releases/Windows/Installer

echo "==> Step 1: Compiling vexi.exe and collecting DLLs in Arch container..."
podman run --rm -v "$REPO_ROOT:/workspace:z" docker.io/archlinux:latest bash /workspace/packaging/build_windows_inside_container.sh

echo "==> Step 2: Compiling GSettings Schemas..."
if command -v glib-compile-schemas &>/dev/null; then
    glib-compile-schemas releases/Windows/staging/share/glib-2.0/schemas/
fi

echo "==> Step 3: Copying Application Assets to staging..."
cp -rL SVGs releases/Windows/staging/SVGs
cp -rL SVGs_pngs releases/Windows/staging/SVGs_pngs
cp -r icons releases/Windows/staging/icons
cp logo.png releases/Windows/staging/logo.png

echo "==> Step 4: Packaging Portable Release..."
rm -rf releases/Windows/Portable/Vexi releases/Windows/Portable/Vexi-Windows-Portable.zip
cp -r releases/Windows/staging releases/Windows/Portable/Vexi
touch releases/Windows/Portable/Vexi/.portable

cd releases/Windows/Portable
zip -q -r Vexi-Windows-Portable.zip Vexi/
cd "$REPO_ROOT"

echo "==> Step 5: Building Windows Setup Installer (NSIS)..."
rm -f releases/Windows/Installer/Vexi-Installer.exe
podman run --rm -v "$REPO_ROOT:/workspace:z" docker.io/ubuntu:latest bash -c \
    "apt-get update -qq && apt-get install -y -qq nsis >/dev/null 2>&1 && makensis /workspace/packaging/installer.nsi"

echo "==> Step 6: Cleaning up staging directory..."
rm -rf releases/Windows/staging

echo "=== All Windows Releases Generated Successfully ==="
ls -lh releases/Windows/Installer/Vexi-Installer.exe
ls -lh releases/Windows/Portable/Vexi-Windows-Portable.zip
