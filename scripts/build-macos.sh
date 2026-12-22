#!/bin/bash
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
obs_app=${1:-/Applications/OBS.app}
deps="$root/.deps"
build="$root/build-release-macos-arm64"
obs_version=30.0.0
browser_revision=08a0ada1d77b7003735823ff07cf1be1fb427ac1
deps_version=2023-11-03

if [[ $(uname -m) != arm64 ]]; then
  echo 'Use an Apple Silicon Mac.' >&2
  exit 1
fi
mkdir -p "$deps"

fetch_obs_app() (
  local destination=$1 temp mounted=0
  temp=$(mktemp -d "$deps/obs-app.XXXXXX")
  cleanup() {
    if [[ $mounted == 1 ]]; then
      hdiutil detach "$temp/mount" || return 1
    fi
    rm -rf "$temp"
  }
  trap cleanup EXIT
  curl --fail --location --retry 2 \
    "https://github.com/obsproject/obs-studio/releases/download/$obs_version/OBS-Studio-$obs_version-macOS-Apple.dmg" \
    --output "$temp/OBS.dmg"
  echo "a4bd98bc5bf224ef545f264188969a3d39a3e5e275686b8447e8ad7cc704aafc  $temp/OBS.dmg" | shasum -a 256 -c -
  mkdir "$temp/mount"
  hdiutil attach -readonly -nobrowse -mountpoint "$temp/mount" "$temp/OBS.dmg"
  mounted=1
  ditto "$temp/mount/OBS.app" "$temp/OBS.app"
  hdiutil detach "$temp/mount"
  mounted=0
  codesign --verify --verbose=2 "$temp/OBS.app"
  mv "$temp/OBS.app" "$destination"
)

# Use an existing baseline app when available, otherwise cache the official
# baseline for linking without changing the user's installed OBS.
installed_version=$(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' \
  "$obs_app/Contents/Info.plist" 2>/dev/null || true)
if [[ "$installed_version" != "$obs_version" || ! -d "$obs_app/Contents/Frameworks/libobs.framework" ]]; then
  obs_app="$deps/OBS-$obs_version.app"
  if [[ ! -d "$obs_app" ]]; then
    fetch_obs_app "$obs_app"
  fi
fi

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
  "$deps/qt6-$deps_version" 0 ba4a7152848da0053f63427a2a2cb0a199af3992997c0db08564df6f48c9db98
fetch "$release_url/macos-deps-$deps_version-universal.tar.xz" \
  "$deps/obs-deps-$deps_version" 0 90c2fc069847ec2768dcc867c1c63b112c615ed845a907dc44acab7a97181974

cmake --fresh -S "$root" -B "$build" -G Ninja \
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
