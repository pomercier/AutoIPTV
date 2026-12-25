# Security Improvements Report — AutoIPTV Linux

## Summary

Security hardening changes applied to the Linux/PC build.

## 1) Network transport safety (critical)

- Network requests should use secure transport whenever possible (HTTPS/TLS).
- URL validation rejects invalid/non-HTTP(S) sources before use.

## 2) Network error handling

- Requests use redirect handling and bounded timeouts to avoid hangs.
- Errors are surfaced clearly and failed sources do not corrupt existing data.

## 3) Release build hardening

`pc/CMakeLists.txt` enables release optimizations and platform-appropriate linker flags:

- `-O3 -DNDEBUG` for Release builds (GCC/Clang)
- Linux-only `--gc-sections` (not applied on macOS/Windows)

## Verification

- CMake Release build succeeds.
- QtTest suites pass (`core_tests`, `ui_tests`, `player_tests`, `player_tests_fr_CA`).

## Recommended release command

```bash
cmake -S pc -B pc/build -DCMAKE_BUILD_TYPE=Release
cmake --build pc/build -j$(nproc)
ctest --test-dir pc/build --output-on-failure
```
