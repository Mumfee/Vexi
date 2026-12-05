#!/usr/bin/env bash
set -e

echo "==> Configuring pacman in Arch container..."
sed -i 's/^SigLevel = .*/SigLevel = Never/' /etc/pacman.conf

if ! grep -q '\[ucrt64\]' /etc/pacman.conf; then
cat << 'EOF' >> /etc/pacman.conf

[ucrt64]
SigLevel = Never
Server = https://repo.msys2.org/mingw/ucrt64/
Server = https://mirror.msys2.org/mingw/ucrt64/
EOF
fi

echo "==> Synchronizing package databases..."
pacman -Sy --noconfirm

echo "==> Installing cross-compiler and build tools..."
yes y | pacman -S --noconfirm --needed --overwrite "*" mingw-w64-gcc mingw-w64-binutils pkgconf make

echo "==> Installing Windows UCRT64 GTK4, Libadwaita, and librsvg libraries..."
yes y | pacman -S --noconfirm --needed --overwrite "*" \
    mingw-w64-ucrt-x86_64-gcc-libs \
    mingw-w64-ucrt-x86_64-libadwaita \
    mingw-w64-ucrt-x86_64-librsvg \
    mingw-w64-ucrt-x86_64-cairo || true

export PKG_CONFIG_PATH="/ucrt64/lib/pkgconfig:/ucrt64/share/pkgconfig"

echo "==> MinGW CFLAGS:"
pkgconf --cflags libadwaita-1 librsvg-2.0 cairo cairo-svg

echo "==> MinGW LIBS:"
pkgconf --libs libadwaita-1 librsvg-2.0 cairo cairo-svg

cd /workspace

mkdir -p releases/Windows/staging

echo "==> Compiling Windows application icon resource..."
x86_64-w64-mingw32-windres packaging/flagmaker.rc -O coff -o releases/Windows/staging/vexi_res.o

echo "==> Compiling vexi.exe for Windows..."
x86_64-w64-mingw32-gcc -O2 -Wall -Wextra \
    -Isrc -Ivendor/cjson \
    $(pkgconf --cflags libadwaita-1 librsvg-2.0 cairo cairo-svg) \
    src/main.c \
    src/color_utils.c \
    src/square_color_button.c \
    src/flag_data.c \
    src/workspace.c \
    src/svg_viewer.c \
    src/object_row.c \
    src/flag_maker_window.c \
    src/startup_window.c \
    src/flag_generator.c \
    src/path_utils.c \
    vendor/cjson/cJSON.c \
    releases/Windows/staging/vexi_res.o \
    $(pkgconf --libs libadwaita-1 librsvg-2.0 cairo cairo-svg) \
    -lm -mwindows \
    -o releases/Windows/staging/vexi.exe

rm -f releases/Windows/staging/vexi_res.o

echo "==> vexi.exe compiled successfully!"
ls -lh releases/Windows/staging/vexi.exe

echo "==> Copying required Windows runtime DLLs from MSYS2 UCRT64 toolchain..."
cp -v /ucrt64/bin/*.dll releases/Windows/staging/ 2>/dev/null || true

echo "==> Copying GSettings schemas and icon assets..."
mkdir -p releases/Windows/staging/share/glib-2.0/schemas
cp -r /ucrt64/share/glib-2.0/schemas/* releases/Windows/staging/share/glib-2.0/schemas/

mkdir -p releases/Windows/staging/share/icons
if [ -d /ucrt64/share/icons/Adwaita ]; then
    cp -r /ucrt64/share/icons/Adwaita releases/Windows/staging/share/icons/
fi
if [ -d /ucrt64/share/icons/hicolor ]; then
    cp -r /ucrt64/share/icons/hicolor releases/Windows/staging/share/icons/
fi

echo "==> Copying Vexi application icons to hicolor theme..."
mkdir -p releases/Windows/staging/share/icons/hicolor/scalable/apps
mkdir -p releases/Windows/staging/share/icons/hicolor/512x512/apps
mkdir -p releases/Windows/staging/share/icons/hicolor/256x256/apps
mkdir -p releases/Windows/staging/share/icons/hicolor/128x128/apps
cp data/io.github.mumfee.Vexi.svg releases/Windows/staging/share/icons/hicolor/scalable/apps/io.github.mumfee.Vexi.svg
cp data/io.github.mumfee.Vexi.png releases/Windows/staging/share/icons/hicolor/512x512/apps/io.github.mumfee.Vexi.png
cp data/io.github.mumfee.Vexi-256.png releases/Windows/staging/share/icons/hicolor/256x256/apps/io.github.mumfee.Vexi.png
cp data/io.github.mumfee.Vexi-128.png releases/Windows/staging/share/icons/hicolor/128x128/apps/io.github.mumfee.Vexi.png

echo "==> Container compilation and DLL collection complete!"
