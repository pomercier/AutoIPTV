# Validation Report — 2026-12-20

## Results

- JVM tests for real M3U/XMLTV/merge/EPG matching sources: passed.
- Manifest and XML resources: syntax parse passed.
- Gradle wrapper 8.11.1 extracted and ZIP integrity verified.
- Full Gradle build could not be completed in this sandbox (socket/daemon restrictions before compilation).
- Dependencies not fully present in local cache; external DNS unavailable in sandbox.
- ADB unavailable in sandbox. No Shield/emulator test.
- APK was not produced in that sandbox run.

## Post-build checklist

1. Install arm64-compatible APK on Shield Pro and verify Leanback launch.
2. Verify first sync, Canada/France URLs, schedules and real EPG matching.
3. Test D-pad on all views, TV keyboard fields, back focus, long-press OK.
4. Test HLS, DASH, progressive, HTTP 403/404/503 and 8s timeout.
5. Verify counters after two failures, 5s playback, URL change and reset.
6. Verify resume after stop/restart, deferred periodic tasks, offline behavior.
7. Measure XMLTV/playback memory and stability after 100 zaps; ensure hardware codecs are used when supported.
8. Test APK install only with two builds signed by the same key, SHA-256 check and user confirmation.

## Player revision 1.0.1 — 2026-12-20

- JVM: 14/14 production tests outside Android, including playback state machine tests.
- Media3: instrumented test added (local H.264/AAC pattern, ImageReader surface, real frame reception, health reset after 5s, fast session replacement and late-release protection).
- APK build and instrumented run not confirmed in sandbox due to Gradle/socket restrictions.

## 2026-12-24 — preview, health, backup, versioning (Android 1.0.3+ / PC 1.2.0+)

- Versioning centralized in `version.properties`: Gradle (`versionCode`/`versionName`), CMake (`version.h`) and Qt settings label use the same source; `tools/release.sh` bumps, syncs READMEs, tests, builds APK + PC and prints SHA-256 (`--no-bump` rebuilds current version).
- Android: `./build-apk.sh` passed — JVM unit tests 38/38 (`CoreTest` 24, `M3uParserTest` 7, `ProbeIntegrationTest` 7), lint 0 errors / 19 warnings, debug APK and instrumented test APK built.
- Android: `ProbeIntegrationTest` uses a local HTTP server (TS, HLS variant→segment, dead HLS, 404, timeout, partial HLS transfer, global outage, backoff and restore) and verifies no changes on global outage.
- Android: guide preview uses one reusable ExoPlayer with explicit audio focus, adjustable/muted sound (default 50%), accent/case-insensitive search for channels and programs, and PC-compatible backup/restore.
- Android: eliminated channels are automatically rechecked with backoff (24h → 48h → … 7 days) and restored on success; preview errors never affect health.
- PC: CMake/Ninja Release build passed; `ctest` 4/4 suites (`core_tests`, `ui_tests`, `player_tests`, `player_tests_fr_CA`) passed.
- PC: core tests cover local HTTP server (TS/HLS/404/timeout/partial HLS/global outage/DB elimination and restore), backup, search and backoff; UI tests cover accented/program search and preview sound settings.
- PC: offscreen demo guide capture shows preview in top-left with title/time/progress overlay.
- Offline core script: `tools/test-core-offline.sh` 24/24 passed.
- Real network stream verification, preview playback, Media3 audio focus, and hardware rendering were not validated in sandbox.
