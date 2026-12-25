#!/usr/bin/env bash
# Single release entry point: optionally bumps version.properties, syncs README version
# references, builds/tests Android APK and PC binary, then prints SHA-256 hashes.
set -euo pipefail
cd "$(dirname "$0")/.."
bump=1
for arg in "$@"; do
    case "$arg" in
        --no-bump) bump=0 ;;
        -h|--help)
            echo "Usage: tools/release.sh [--no-bump]"
            echo "  --no-bump  build current version.properties without incrementing it"
            exit 0 ;;
        *) echo "Option inconnue : $arg" >&2; exit 2 ;;
    esac
done

python3 - "$bump" <<'PY'
from pathlib import Path
import re, sys
bump = sys.argv[1] == "1"
path = Path("version.properties")
values = dict(line.split("=", 1) for line in path.read_text().splitlines() if "=" in line)
def patch(version):
    parts = version.split(".")
    while len(parts) < 3: parts.append("0")
    parts[-1] = str(int(parts[-1]) + 1)
    return ".".join(parts[:3])
if bump:
    values["ANDROID_VERSION_CODE"] = str(int(values["ANDROID_VERSION_CODE"]) + 1)
    values["ANDROID_VERSION_NAME"] = patch(values["ANDROID_VERSION_NAME"])
    values["PC_VERSION"] = patch(values["PC_VERSION"])
    path.write_text("".join(f"{k}={values[k]}\n" for k in ("ANDROID_VERSION_CODE", "ANDROID_VERSION_NAME", "PC_VERSION")))

code = values["ANDROID_VERSION_CODE"]
name = values["ANDROID_VERSION_NAME"]
pc = values["PC_VERSION"]

readme = Path("README.md")
if readme.exists():
    text = readme.read_text()
    text = re.sub(r'"versionCode"\s*:\s*\d+', f'"versionCode":{code}', text)
    text = re.sub(r'(?m)^Version Android : .*$', f"Version Android : {name} (versionCode {code}) • Version PC : {pc}", text)
    if "Version Android :" not in text:
        text = text.replace("\n## Compiler et installer", f"\nVersion Android : {name} (versionCode {code}) • Version PC : {pc}\n\n## Compiler et installer", 1)
    readme.write_text(text)
pc_readme = Path("pc/README.md")
if pc_readme.exists():
    text = pc_readme.read_text()
    text = re.sub(r'(?m)^# AutoIPTV PC — .*$', f"# AutoIPTV PC — {pc} (GPL-3.0-only)", text)
    pc_readme.write_text(text)
print(f"Versions : Android {name} (code {code}) • PC {pc}")
PY

echo "== Android =="
./build-apk.sh
echo "== PC =="
if [[ ! -f pc/build/CMakeCache.txt ]]; then
    cmake -S pc -B pc/build -G Ninja -DCMAKE_BUILD_TYPE=Release
else
    cmake -S pc -B pc/build
fi
cmake --build pc/build -j"${JOBS:-$(nproc)}"
ctest --test-dir pc/build --output-on-failure
apk="app/build/outputs/apk/debug/app-debug.apk"
pc_bin="pc/build/autoiptv"
test -s "$apk"
test -x "$pc_bin"
echo "== Hashes =="
sha256sum "$apk" "$pc_bin"
printf '\nAPK : %s/%s\nPC  : %s/%s\n' "$PWD" "$apk" "$PWD" "$pc_bin"
