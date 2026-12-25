#!/usr/bin/env bash
# Build the APK and run the actual hardware/device regression when a Shield is available.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ -z "${JAVA_HOME:-}" && -d /usr/lib/jvm/java-21-openjdk ]]; then export JAVA_HOME=/usr/lib/jvm/java-21-openjdk; fi
export ANDROID_HOME="${ANDROID_HOME:-$HOME/Android/Sdk}"
./build-apk.sh
adb="${ANDROID_HOME}/platform-tools/adb"
if [[ ! -x "$adb" ]]; then adb=adb; fi
"$adb" get-state || { echo "Shield non accessible : autorisez ADB avant le test Media3." >&2; exit 1; }
./gradlew --no-daemon --console=plain :app:connectedDebugAndroidTest
