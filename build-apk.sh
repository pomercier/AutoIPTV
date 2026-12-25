#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
if [[ -z "${JAVA_HOME:-}" && -d /usr/lib/jvm/java-21-openjdk ]]; then export JAVA_HOME=/usr/lib/jvm/java-21-openjdk; fi
export ANDROID_HOME="${ANDROID_HOME:-$HOME/Android/Sdk}"
./gradlew --no-daemon --console=plain :app:testDebugUnitTest :app:lintDebug :app:assembleDebug :app:assembleDebugAndroidTest "$@"
apk=app/build/outputs/apk/debug/app-debug.apk
test -s "$apk"
version_code=$(grep '^ANDROID_VERSION_CODE=' version.properties | cut -d= -f2)
version_name=$(grep '^ANDROID_VERSION_NAME=' version.properties | cut -d= -f2)
printf 'Android version %s (code %s)\n' "$version_name" "$version_code"
sha256sum "$apk"
printf '\nAPK: %s/%s\n' "$PWD" "$apk"
