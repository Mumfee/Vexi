# Vexi

A fast, native **GTK4 & Libadwaita** desktop studio — and installable **Web App / PWA** — for designing, customizing, and exporting custom flags.

- **Try Vexi on the Web / Mobile (PWA):** https://mumfee.github.io/Vexi/ *(works offline on iOS, Android, and Desktop — tap "Add to Home Screen" on mobile to install)*
- **Desktop Downloads (Linux Flatpak & Windows):** https://github.com/Mumfee/Vexi/releases

## Features

- **Modern Native Desktop UI**: Built in C with GTK4, Libadwaita, and Cairo for smooth interactive vector rendering, dark/light theme support, and instant startup.
- **Project Hub**: Browse, search, open, rename, and delete saved `.flag` projects with live rendered previews.
- **Interactive Vector Canvas**:
  - Drag objects directly on the canvas with visual center snap guides, rotation stalk handle, and proportional corner scaling.
  - Clicking an object on the canvas automatically highlights and scrolls directly to its inspector controls.
  - **50-step Undo / Redo** (`Ctrl+Z` / `Ctrl+Shift+Z`), **Save / Save As** (`Ctrl+S` / `Ctrl+Shift+S`), and keyboard shortcuts (`Delete`, `Ctrl+D` duplicate).
- **1,410 Verified Public Domain & CC0 Emblems**:
  - Searchable emblem shelf with tags, favorites, and asynchronous background thumbnail loading.
  - Includes heraldic animals, crosses, crowns, shields, weapons, castles, Japanese *kamon*, celestial & sci-fi charges, botanicals, and 80 Public Domain national flag emblems.
  - Automatic in-place color palette extraction & swapping on any SVG emblem.
  - Import your own custom SVGs directly into the shelf.
- **Random Flag Generator**: Generate balanced, vexillology-inspired flags (tricolors, bicolors, Nordic crosses, saltires, chevrons, cantons, and centered charges) with one click.
- **Stripes & Aspect Ratios**: Horizontal, vertical, and diagonal stripes plus quick aspect ratio presets (`2:1`, `3:2`, `5:3`, `1:1`, or custom).
- **Crisp Export & Headless CLI**: Export high-resolution **PNG** or resolution-independent **SVG** from the GUI or via CLI.

## Building from Source

```bash
make
./vexi
```

Run the test suite:
```bash
make test
```

Install system-wide or into a prefix (used by Flatpak):
```bash
make install PREFIX=/usr/local
```

### Headless CLI Export
```bash
./vexi --export my_flag.flag output.svg
```

## Packaging

- **Linux Flatpak (local bundle):** `bash packaging/build_flatpak.sh` → `releases/Linux/vexi.flatpak`
- **Flathub manifest:** [io.github.mumfee.Vexi.yml](io.github.mumfee.Vexi.yml)
- **Windows (Installer + Portable):** `bash packaging/build_windows.sh`

## Licensing

- **Application Code:** MIT License ([LICENSE](LICENSE))
- **Built-in Emblem Library (`SVGs/`):** 100% Public Domain / CC0 1.0 Universal — full provenance and audit trail in [SVGs/CREDITS.md](SVGs/CREDITS.md) and [SVGs/LICENSES.json](SVGs/LICENSES.json).
- **Vendored JSON Parser (`vendor/cjson/`):** MIT License.
