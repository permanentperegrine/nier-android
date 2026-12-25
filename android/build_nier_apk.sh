#!/usr/bin/env bash
# NieR's APK on Linux: the same steps as build_apk.ps1 -Game nier -Nce (which needs Windows).
# Needs ANDROID_HOME (NDK 28.2.13676358, build-tools 35.0.0, platform android-35), VULKAN_SDK (with Include/), a JDK,
# cmake, ninja, zip, private/third_party/opus-1.5.2 (without it there is no Opus sound) and libspirvharness.so
# (games/nier/tools/build_harness_android.sh). KEYSTORE: the signing key, default ~/.android/debug.keystore; updates
# only install over an APK signed with the same key.
# VERSION_SUFFIX: after the version's name, which the exported logs hold ("-test33").
# Usage: android/build_nier_apk.sh [--release]     -> private/nier/apk_nce/nier.apk
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
release=OFF
[ "${1:-}" = --release ] && release=ON
ndk="$ANDROID_HOME/ndk/28.2.13676358"
bt="$ANDROID_HOME/build-tools/35.0.0"
jar="$ANDROID_HOME/platforms/android-35/android.jar"
bin="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin"
build="$root/private/nier/ba_nce"
out="$root/private/nier/apk_nce"
ks="${KEYSTORE:-$HOME/.android/debug.keystore}"
harness="$root/private/build/spirv_harness_android_nier/libspirvharness.so"
[ -f "$harness" ] || { echo "missing $harness: build it with games/nier/tools/build_harness_android.sh" >&2; exit 1; }
[ -f "$ks" ] || { echo "missing signing key $ks" >&2; exit 1; }

cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a \
    -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static -DNX_GAME=nier -DNX_NCE=ON -DNX_RELEASE=$release
cmake --build "$build" --target nier nierimport

rm -rf "$out"
mkdir -p "$out/lib/arm64-v8a" "$out/classes" "$out/dex"
hooks="$build/adrenotools/src/hook"
for so in "$build/libnier.so" "$build/libnierimport.so" "$harness" "$hooks"/lib{hook_impl,main_hook,file_redirect_hook,gsl_alloc_hook}.so; do
    "$bin/llvm-strip" --strip-unneeded -o "$out/lib/arm64-v8a/$(basename "$so")" "$so"
done
"$bt/aapt2" compile --dir "$root/android/res" -o "$out/res.zip"
"$bt/aapt2" compile --dir "$root/games/nier/icon/res" -o "$out/icon.zip"
sed 's|<application|<application android:icon="@mipmap/ic_launcher"|' "$root/games/nier/AndroidManifest.xml" |
    sed "s|\(android:versionName=\"[^\"]*\)|\1${VERSION_SUFFIX:-}|" > "$out/AndroidManifest.xml"
"$bt/aapt2" link -o "$out/base.apk" -I "$jar" --manifest "$out/AndroidManifest.xml" "$out/res.zip" "$out/icon.zip"
find "$root/games/nier/java" -name '*.java' > "$out/sources.txt"
javac -encoding UTF-8 -source 1.8 -target 1.8 -Xlint:-options -bootclasspath "$jar" -d "$out/classes" @"$out/sources.txt"
find "$out/classes" -name '*.class' > "$out/classes.txt"
"$bt/d8" --release --min-api 29 --lib "$jar" --output "$out/dex" @"$out/classes.txt"
(cd "$out" && zip -q -r base.apk lib && zip -q -j base.apk dex/classes.dex)
"$bt/zipalign" -f -p 4 "$out/base.apk" "$out/aligned.apk"
"$bt/apksigner" sign --ks "$ks" --ks-pass pass:android --key-pass pass:android --out "$out/nier.apk" "$out/aligned.apk"
"$bt/apksigner" verify "$out/nier.apk"
echo "APK: $out/nier.apk ($(du -h "$out/nier.apk" | cut -f1))"
