# AutoIPTV PC — 1.2.6 (GPL-3.0-only)

Native Linux x86-64 desktop app (Qt 6 + libmpv). It shares the same core logic as the Android app: M3U parsing/dedup, XMLTV EPG, channel/EPG matching, stream health checks, and portable backup.

## Run

```bash
cd /home/pomercier/Disque_dur/Projet_tv
./pc/launch.sh
```

Built binary: `pc/build/autoiptv`.

## Build

```bash
# Dependencies (Arch/CachyOS)
sudo pacman -S --needed qt6-base qt6-multimedia-ffmpeg mpv zlib cmake ninja gcc pkgconf

cmake -S pc -B pc/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build pc/build -j4
ctest --test-dir pc/build --output-on-failure
```

From repo root (Android + PC, tests, hashes):

```bash
./tools/release.sh
./tools/release.sh --no-bump
```

PC version comes from the root `version.properties` (shared with Android) and is injected by CMake.

## Demo mode (offline, isolated temp DB/settings)

```bash
./pc/launch.sh --demo
```

## Controls

- Mouse: double-click channel, click categories/tabs, right-click favorite.
- Keyboard/remote-mapped keys: arrows/Enter to navigate. Long Enter (650 ms) or `F`: favorite.
- Guide preview appears in the top-left (title/time/progress). Preview volume is configurable in Settings (muted or ±10%, default 50%). It does not change fullscreen system volume.
- Search is accent/case/space-insensitive (channels and program titles/descriptions).
- Settings: backup/restore (UTF-8 text format compatible with Android), time zone, language, and video recording destination (any folder or internal/external drive on Linux, Windows, macOS).
- Fullscreen playback: `Space`/`P` live pause & indefinite delayed playback (disk-backed timeshift), `←`/`]` seek ±15 s, `L` jump back to live, `K` live lossless recording to open Matroska (`.mkv`), Up/Down zap, Enter OSD (5s), Right/I/Menu tracks, `F` favorite, `R` reload, Esc back to guide. `F11` toggles fullscreen in guide.

## Sync & Health

- Auto sync on launch and by schedule (M3U 12h, EPG 24h, health 6h and after M3U).
- Health probe follows HLS variants/segments (up to 3 levels).
- Clear failures (HTTP 4xx, HTML instead of media, empty/invalid HLS, dead segment) remove channels from active list.
- Ambiguous network errors are confirmed and require repeated failures; a global outage makes no destructive changes.
- Removed channels are retried automatically with backoff (24h → 48h → … 7 days) and restored on success.
- EPG is streamed (zlib + QXmlStreamReader), transactionally published per source. Old guide is kept on failure.

## Player fallback

OpenGL rendering is preferred. If context/video output fails, playback falls back to a libmpv software/memory rendering path for compatibility. Force it with:

```bash
AUTOIPTV_RENDERER=software ./pc/launch.sh
```

Local playback test without touching the IPTV DB:

```bash
./pc/launch.sh --test-video "$PWD/app/src/androidTest/assets/playback_fixture.mp4"
```

## Notes

- Android and PC have separate local DBs; use backup export/import to move favorites/settings/health.
- Real network playback and hardware acceleration still require validation on target hardware.
