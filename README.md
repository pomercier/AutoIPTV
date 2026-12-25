<div align="center">

# 📺 AutoIPTV

### A clean, fast IPTV TV guide — built to just work.

**Android / Google TV / NVIDIA Shield** · **PC: Linux / Windows / macOS (Qt 6 + MPV)** · **No account** · **No telemetry**

[![Release](https://img.shields.io/github/v/release/pomercier/AutoIPTV?label=release&color=00E5FF)](https://github.com/pomercier/AutoIPTV/releases/latest)
[![Android](https://img.shields.io/badge/Android-1.0.8-3DDC84?logo=android&logoColor=white)](#-android--google-tv)
[![PC](https://img.shields.io/badge/PC-1.2.5-41CD52?logo=qt&logoColor=white)](#-desktop-pc)
[![License](https://img.shields.io/badge/License-GPL--3.0-blue.svg)](LICENSE)
[![Kotlin](https://img.shields.io/badge/Kotlin-Compose%20TV-7F52FF?logo=kotlin&logoColor=white)](#-tech-stack)
[![C++](https://img.shields.io/badge/C%2B%2B20-Qt%206-00599C?logo=cplusplus&logoColor=white)](#-tech-stack)

<br/>

*Public IPTV sources + a real TV guide + instant playback — without subscriptions, tracking, or clutter.*

<br/>

<img src="docs/screenshot-guide-en.png" alt="AutoIPTV — TV Guide" width="100%" />

</div>

---

## Why AutoIPTV

Most IPTV apps make you fight the interface. AutoIPTV focuses on the experience that matters: **open the guide, see what’s on, press play**.

- **Built for the couch**: remote/D-pad friendly UI (Android TV) and keyboard-friendly desktop UI.
- **Reliable by design**: dead streams are detected, hidden, and automatically rechecked.
- **Private**: no account, no analytics, no backend.
- **Yours to control**: every M3U/EPG source is editable.

---

## ✨ Features

### 📡 Channels & Sources
- Preconfigured **public IPTV sources** (FR / EN / CA / US via `iptv-org`) — fully editable.
- Add **unlimited** M3U playlists and EPG sources.
- Smart **deduplication** (URLs + channels) to keep the guide clean.
- Quick presets (full / Canada+French / lightweight North America).

### 🗓️ TV Guide (EPG)
- Modern **EPG grid** with current program, upcoming show, and live progress.
- Program details: title, time range, description.
- **Fast search** across channels, categories, countries, and program titles/descriptions (accent-insensitive).
- Filters: **Favorites**, category, language, country, “with guide only”.

### ▶️ Playback & Preview
- Instant channel playback (HLS supported).
- **Live video preview** inside the guide (top-left) with program overlay.
- Preview audio controls: **mute / volume** (default 50%, preview-only; fullscreen keeps system volume).
- Audio/subtitle track selection (Android player).

### 🩺 Stream Health (Auto-Heal)
- Automatic stream verification after sync (and periodic checks).
- A channel is removed from the active list only on clear failures (HTTP 4xx, HTML instead of media, empty/invalid HLS, dead segments).
- Ambiguous network errors get confirmation and require repeated failures.
- Removed channels are **automatically retried** (24h → 48h → … up to 7 days) and **restored** when they work again.
- Global network outage = no destructive changes.

### 🕒 Time Zone (Guide Display)
- Guide time zone setting: **Automatic (system)** or manual selection.
- Includes `America/Toronto` (**DST automatic**, default), fixed `UTC-05:00` (Eastern GMT-5), and common regional zones.
- Times are displayed in **your** selected zone (not the broadcaster’s country time).

### 🌍 Language
- App language setting: **Automatic (system)** / **English** / **Français**.
- Automatic detection with **English fallback** when uncertain.

### 💾 Backup & Restore
- Export/import a portable text backup (PC ↔ Android compatible).
- Includes: M3U/EPG URLs, settings, favorites, stream health state.

### 🔄 Updates & Privacy
- Android: automatic GitHub release check on startup (via `update.json` published with releases) + in-app prompt to download and install the new APK.
- Manual check/install also available in Settings.
- **No account. No telemetry. No tracking.** Playback goes directly to stream sources.

---

## 📱 Android / Google TV

- **Compose for TV** UI optimized for remote navigation (D-pad/focus).
- **Media3 / ExoPlayer** playback (HLS), audio/subtitle tracks.
- Reusable preview player (stable memory) with proper audio focus handling.
- Background sync with **WorkManager** (M3U/EPG/health), parallel EPG ingestion.

### Build

```bash
./gradlew :app:assembleDebug
# APK: app/build/outputs/apk/debug/app-debug.apk
```

Requirements: Android SDK + JDK 17.

---

## 🖥️ Desktop PC

Native desktop app powered by **Qt 6 / C++20** + **libmpv** (hardware-accelerated playback).

- Same core logic as Android: M3U parsing, dedup/merge, XMLTV EPG, matching, health checks, backup.
- Robust HTTP socket probing/downloading path for sync stability.

### Build (Linux)

```bash
cmake -S pc -B pc/build -DCMAKE_BUILD_TYPE=Release
cmake --build pc/build -j$(nproc)
./pc/build/autoiptv
```

Arch/CachyOS deps: `qt6-base qt6-multimedia-ffmpeg mpv`.

```bash
# Local Arch package
tools/build-arch.sh
```

### Build (Windows / macOS)

```bash
cmake -S pc -B pc/build -DCMAKE_BUILD_TYPE=Release
cmake --build pc/build --config Release
```

Requirements: Qt 6 (Core/Gui/Widgets/Network/Sql/OpenGLWidgets) + libmpv + CMake + a C++20 compiler.

> **Packaging:** Linux AppImage is published in Releases. Windows/macOS desktop packaging is prepared via GitHub Actions workflow (`.github/workflows/release-desktop.yml`) because native binaries must be built on their target OS.

---

## 📦 Install

See [docs/INSTALL.md](docs/INSTALL.md) for Linux (AppImage/deb/rpm/pacman), Windows, macOS and Android install/update commands.

Quick Linux install:
```bash
curl -fsSL https://raw.githubusercontent.com/pomercier/AutoIPTV/master/scripts/install-linux.sh | bash
```

## 🧪 Tests

```bash
# Desktop
ctest --test-dir pc/build --output-on-failure
tools/test-pc-offline.sh

# Offline core tests
tools/test-core-offline.sh

# Android
./gradlew testDebugUnitTest
```

---

## 🧰 Tech Stack

- **Android:** Kotlin, Jetpack Compose for TV, Media3/ExoPlayer, Room, WorkManager, OkHttp
- **Desktop:** C++20, Qt 6, libmpv, SQLite
- **Shared concepts:** M3U/XMLTV parsing, channel dedup/merge, EPG matching, stream health policy, portable backup format

---

## 🔐 Privacy

- No account.
- No telemetry.
- No tracking.
- M3U/EPG sources are public URLs you control.

---

## 📄 License

[GPL-3.0](LICENSE)
