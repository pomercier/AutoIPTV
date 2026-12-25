#!/usr/bin/env bash
# Compile the actual production models, parsers and merge code with annotation-only Room stubs.
# This does NOT test Room, Android, ExoPlayer, Compose, or the APK.
set -euo pipefail
cd "$(dirname "$0")/.."
KOTLIN_HOME="${KOTLIN_HOME:-/opt/android-studio/plugins/Kotlin/kotlinc}"
export JAVA_HOME="${JAVA_HOME:-/usr/lib/jvm/java-21-openjdk}"
cache="${GRADLE_USER_HOME:-$HOME/.gradle}/caches/modules-2/files-2.1"
findjar() { find "$cache/$1" -name "$2" -type f -print -quit; }
xml=$(findjar net.sf.kxml/kxml2 'kxml2-2.3.0.jar')
junit=$(findjar junit/junit 'junit-4.13.2.jar')
hamcrest=$(findjar org.hamcrest/hamcrest-core 'hamcrest-core-1.3.jar')
coroutines="$KOTLIN_HOME/lib/kotlinx-coroutines-core-jvm.jar"
cp="$xml:$junit:$hamcrest:$coroutines"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
cat > "$tmp/RoomAnnotations.kt" <<'STUB'
package androidx.room
annotation class Entity(val primaryKeys: Array<String> = [], val indices: Array<Index> = [])
annotation class Index(vararg val value: String)
annotation class PrimaryKey
STUB
src=app/src/main/java/com/tv/autoiptv
"$KOTLIN_HOME/bin/kotlinc" -classpath "$cp" -d "$tmp/test.jar" "$tmp/RoomAnnotations.kt" "$src/data/local/Entities.kt" "$src/data/remote/M3uParser.kt" "$src/data/remote/LimitedInput.kt" "$src/data/remote/StreamClassifier.kt" "$src/data/remote/XmltvStreamingParser.kt" "$src/data/repository/ChannelDeduplicator.kt" "$src/data/repository/DefaultSources.kt" "$src/data/repository/PlaylistMerge.kt" "$src/data/repository/EpgMatching.kt" "$src/data/repository/SearchText.kt" "$src/data/repository/Backup.kt" "$src/player/PlaybackReadiness.kt" app/src/test/java/com/tv/autoiptv/CoreTest.kt
"$JAVA_HOME/bin/java" -cp "$tmp/test.jar:$cp:$KOTLIN_HOME/lib/kotlin-stdlib.jar" org.junit.runner.JUnitCore com.tv.autoiptv.CoreTest
