#!/bin/bash
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
obs_app=${1:-/Applications/OBS.app}
deps="$root/.deps"
build="$root/build-release-macos-arm64"
obs_version=33.0.3
browser_revision=08a0ada1d77b7003735823ff07cf1be1fb427ac1
deps_version=2026-10-23

if [[ $(uname -m) != arm64 || ! -d "$obs_app/Contents/Frameworks/libobs.framework" ]]; then
  echo 'Use an Apple Silicon Mac with OBS Studio 33.0.3 installed.' >&2
  exit 1
fi
mkdir -p "$deps"

fetch() {
  local url=$1 destination=$2 strip=$3 hash=${4:-} temp
  [[ ! -d "$destination" ]] || return 0
  temp=$(mktemp -d "$deps/download.XXXXXX")
  curl --fail --location --retry 2 "$url" --output "$temp/archive"
  if [[ -n "$hash" ]]; then
    echo "$hash  $temp/archive" | shasum -a 256 -c -
  fi
  mkdir "$temp/content"
  tar -xf "$temp/archive" --strip-components "$strip" -C "$temp/content"
  mv "$temp/content" "$destination"
  rm "$temp/archive"
  rmdir "$temp"
}

fetch "https://codeload.github.com/obsproject/obs-studio/tar.gz/refs/tags/$obs_version" \
  "$deps/obs-studio-$obs_version" 1
fetch "https://codeload.github.com/obsproject/obs-browser/tar.gz/$browser_revision" \
  "$deps/obs-browser-$browser_revision" 1
release_url="https://github.com/obsproject/obs-deps/releases/download/$deps_version"
fetch "$release_url/macos-deps-qt6-$deps_version-universal.tar.xz" \
  "$deps/qt6-$deps_version" 0 b216560cea8497207f9fc350c713716fb84aec6b973bb0ff8ac6add7734abad5
fetch "$release_url/macos-deps-$deps_version-universal.tar.xz" \
  "$deps/obs-deps-$deps_version" 0 6ded92c5d97f1d1b5effa07be13cc9f539826aa9c65013a15872328e39acffbf

cmake -S "$root" -B "$build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
  -DCMAKE_OSX_SYSROOT="$(xcrun --sdk macosx --show-sdk-path)" \
  -DCMAKE_PREFIX_PATH="$deps/qt6-$deps_version" \
  -DOBS_APP="$obs_app" \
  -DOBS_SOURCE="$deps/obs-studio-$obs_version" \
  -DOBS_DEPS="$deps/obs-deps-$deps_version" \
  -DOBS_BROWSER_SOURCE="$deps/obs-browser-$browser_revision" \
  -DSTREAM_SHARE_BUILD_PLUGIN=ON -DBUILD_TESTING=ON \
  -DSTREAM_SHARE_OBS_SMOKE=OFF -DSTREAM_SHARE_LIVE_DOCK_PROBE=OFF \
  -DSTREAM_SHARE_PROFILE_PROBE=OFF -DSTREAM_SHARE_PANEL_PROBE=OFF
cmake --build "$build"
ctest --test-dir "$build" --output-on-failure
codesign --verify --verbose=2 "$build/stream-share.plugin"
cpack --config "$build/CPackConfig.cmake" -B "$build/packages"
