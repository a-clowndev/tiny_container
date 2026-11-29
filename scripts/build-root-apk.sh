#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
cd "$(dirname "$0")/.."
variant="${1:-debug}"
case "$variant" in
    debug) task=Debug ;;
    release) task=Release ;;
    *) echo "Usage: $0 [debug|release]" >&2; exit 2 ;;
esac
: "${ANDROID_SDK_ROOT:=${ANDROID_HOME:-}}"
: "${ANDROID_NDK_HOME:=${ANDROID_SDK_ROOT}/ndk/27.2.12479018}"
: "${ANDROID_SDK_ROOT:?Set ANDROID_SDK_ROOT to the Android SDK}"
out=app/src/main/jniLibs/arm64-v8a
mkdir -p "$out"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
url=https://github.com/Cateners/tiny_container/releases/download/v4.2.2/jniLibs.zip
sha=b171034338365b4530698bae48f7ac3a7478b3c11b9e803d81a5bd2d3aec0fd8
curl --fail --location --retry 3 --proto '=https' --proto-redir '=https' "$url" -o "$tmp/jniLibs.zip"
printf '%s  %s\n' "$sha" "$tmp/jniLibs.zip" | sha256sum --check
# Accept only regular .so files from the pinned upstream archive; no traversal or symlinks.
python3 - "$tmp/jniLibs.zip" "$out" <<'PY'
import pathlib, stat, sys, zipfile, shutil
archive, output = sys.argv[1:]
seen = set()
with zipfile.ZipFile(archive) as z:
    for entry in z.infolist():
        path = pathlib.PurePosixPath(entry.filename)
        if path.is_absolute() or ".." in path.parts or "\\" in entry.filename:
            raise SystemExit("unsafe zip path")
        if entry.is_dir():
            continue
        mode = entry.external_attr >> 16
        if stat.S_IFMT(mode) not in (0, stat.S_IFREG) or not path.name.endswith(".so"):
            raise SystemExit(f"unexpected native archive entry: {path}")
        if path.name in seen or path.name == "libtcroot.so":
            raise SystemExit(f"duplicate or reserved library: {path}")
        seen.add(path.name)
        with z.open(entry) as src, (pathlib.Path(output) / path.name).open("wb") as dst:
            shutil.copyfileobj(src, dst)
if not seen:
    raise SystemExit("empty native archive")
PY
clang="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android28-clang"
test -x "$clang"
"$clang" -std=c11 -O2 -Wall -Wextra -Werror -fPIE -pie \
    -fstack-protector-strong -Wl,-z,relro,-z,now -Wl,-z,noexecstack \
    app/src/main/cpp/root/tcroot.c -o "$out/libtcroot.so"
bash gradlew --no-daemon ":app:test${task}UnitTest" ":app:assemble${task}"
python3 - "$variant" <<'PY'
import glob, sys, zipfile
apks = glob.glob("app/build/outputs/apk/" + sys.argv[1] + "/*.apk")
assert apks, "APK not produced"
for apk in apks:
    with zipfile.ZipFile(apk) as z:
        assert "lib/arm64-v8a/libtcroot.so" in z.namelist(), "missing root helper"
    print("Root-enabled APK:", apk)
PY
