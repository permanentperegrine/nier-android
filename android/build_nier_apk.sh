#!/usr/bin/env bash
# NieR's APK on Linux: the same steps as build_apk.ps1 -Game nier -Nce (which needs Windows).
# Needs ANDROID_HOME (NDK 28.2.13676358, build-tools 35.0.0, platform android-35), VULKAN_SDK (with Include/), a JDK,
# cmake, ninja, zip, private/third_party/opus-1.5.2 (without it there is no Opus sound) and libspirvharness.so
# (games/nier/tools/build_harness_android.sh). KEYSTORE: the signing key, default ~/.android/debug.keystore; updates
# only install over an APK signed with the same key.
# VERSION_SUFFIX: after the version's name, which the exported logs hold ("-test33").
# --public: the build for others (public_release.sh: its own name, app ID and version; CMake NX_PUBLIC, Release.java). It is
#   signed with KEYSTORE's key, whose password is the first line of KEYSTORE_PASS (a file); never with the debug key.
# BESIDE=1 (with --public): a test version that installs beside the released one (public_release.sh).
# Usage: android/build_nier_apk.sh [--release] [--public]     -> private/nier/apk_nce/nier.apk (--public: apk_public/)
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
release=OFF public=OFF
for a in "$@"; do
    case "$a" in
        --release) release=ON ;;
        --public) public=ON ;;
        *) echo "unknown option $a" >&2; exit 1 ;;
    esac
done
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
pass=pass:android
if [ $public = ON ]; then
    . "$root/android/public_release.sh"
    build="$root/private/nier/ba_public" out="$root/private/nier/apk_public"
    [ -f "${KEYSTORE_PASS:-}" ] || { echo "KEYSTORE_PASS: the file with the signing key's password" >&2; exit 1; }
    pass="file:$KEYSTORE_PASS"
fi

cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a \
    -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static -DNX_GAME=nier -DNX_NCE=ON -DNX_RELEASE=$release \
    -DNX_PUBLIC=$public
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
cp -r "$root/games/nier/java" "$out/java"
rename=()
if [ $public = ON ]; then
    # The classes stay in io.github.nierrecomp; only the installed app's ID, its name and what must be its own differ.
    sed -i -e "s|android:versionCode=\"[^\"]*\"|android:versionCode=\"$PUBLIC_CODE\"|" \
        -e "s|android:versionName=\"[^\"]*\"|android:versionName=\"$PUBLIC_VERSION${VERSION_SUFFIX:-}\"|" \
        -e "s|android:label=\"[^\"]*\"|android:label=\"$PUBLIC_NAME\"|" \
        -e "s|io.github.nierrecomp.logprovider|$PUBLIC_ID.logprovider|" "$out/AndroidManifest.xml"
    rename=(--rename-manifest-package "$PUBLIC_ID")
    sed -i 's|PUBLIC = false|PUBLIC = true|' "$out/java/io/github/nierrecomp/Release.java"
    grep -q 'PUBLIC = true' "$out/java/io/github/nierrecomp/Release.java"
fi
# The licences ask for their texts to go with the program.
mkdir -p "$out/assets"
cp "$root/LICENSE" "$root/THIRD_PARTY_NOTICES.md" "$out/assets/"
cp "$root/third_party/libadrenotools/LICENSE" "$out/assets/LICENSE.libadrenotools"
"$bt/aapt2" link -A "$out/assets" -o "$out/base.apk" -I "$jar" --manifest "$out/AndroidManifest.xml" "${rename[@]}" "$out/res.zip" "$out/icon.zip"
find "$out/java" -name '*.java' > "$out/sources.txt"
javac -encoding UTF-8 -source 1.8 -target 1.8 -Xlint:-options -bootclasspath "$jar" -d "$out/classes" @"$out/sources.txt"
find "$out/classes" -name '*.class' > "$out/classes.txt"
"$bt/d8" --release --min-api 29 --lib "$jar" --output "$out/dex" @"$out/classes.txt"
(cd "$out" && zip -q -r base.apk lib && zip -q -j base.apk dex/classes.dex)
"$bt/zipalign" -f -p 4 "$out/base.apk" "$out/aligned.apk"
"$bt/apksigner" sign --ks "$ks" --ks-pass "$pass" --out "$out/nier.apk" "$out/aligned.apk"
"$bt/apksigner" verify "$out/nier.apk"
echo "APK: $out/nier.apk ($(du -h "$out/nier.apk" | cut -f1))"
