# PC Validation Report — 2026-12-20

## Results

- CMake/Ninja release x86-64, Qt 6.12.1, libmpv 2.6.0: build succeeded.
- QtTest suites: passed.
- M3U: metadata, relative URL, User-Agent, duplicate removal.
- Merge: favorites/health preserved across reorder; reset on URL change.
- EPG: exact ID priority, unambiguous normalized fallback, timezone parsing, streamed gzip XMLTV, French title preference, old guide kept on failure.
- SQLite: failure counting/reset and guide persistence.
- UI: favorites/category/search/settings navigation, hidden-channel filter, Enter/F navigation; offscreen demo capture.
- Real network: unavailable in sandbox.
- Real OpenGL/streams: not validated in sandbox (no external display/hardware path).

## Player fix 1.0.1

- 3 Qt suites: `core_tests`, `ui_tests`, `player_tests`.
- `player_tests` uses real FFmpeg-generated H.264/AAC media (MP4, local HLS, MPEG-TS, local DASH). Checks rendered frames (non-black), audio tracks, 5s playback, missing-file failure, and recovery after rapid zaps.
- Fallback libmpv decode/render path verified with Qt offscreen plugin; test uses null audio output only.
- Real GPU/OpenGL and real IPTV network streams not validated in sandbox.

## 1.0.2 — French locale defect

- Before fix: old test binary under `LC_ALL=fr_CA.utf8` reproduced “Non-C locale detected” then `mpv_create` failure.
- After fix: app normalizes only `LC_NUMERIC` for libmpv; playback test passes under French locale.

## 2026-12-24 — preview, health, backup, versioning (PC 1.2.0+)

- PC version read from root `version.properties` and injected via generated `version.h`; Settings shows centralized version.
- `tools/release.sh` builds/tests Android + PC and prints SHA-256 (`--no-bump` to rebuild current version).
- QtTest suites passed (core/ui/player/player_fr_CA). Core tests cover classifier, HLS variant→segment follow, HTTP 404, timeouts/ambiguous partial transfers, DB elimination, retry backoff (24h → 7 days), automatic restore, and no-change behavior on global outage.
- Core tests also cover accent/case-insensitive search (channels and program title/description), shared backup format (UTF-8/Base64URL, ms↔s timestamps), and round-trip.
- UI tests cover accented program search and preview sound controls (mute/volume step 10%, default 50%).
- Real IPTV network playback and preview stream playback were not validated in sandbox.
