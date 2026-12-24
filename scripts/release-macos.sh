#!/bin/bash
# Run after the Windows release. Without --publish nothing is uploaded.
set -euo pipefail
cd "$(dirname "$0")/.."
case "${1:-}" in
  ""|--publish) ;;
  *) echo 'Usage: bash scripts/release-macos.sh [--publish]' >&2; exit 2 ;;
esac
export GH_REPO=ryons0304/stream-share
version=$(sed -nE 's/^project\(stream-share VERSION ([0-9.]+) .*/\1/p' CMakeLists.txt)
[[ "$version" =~ ^[0-9]+[.][0-9]+[.][0-9]+$ ]]
tag="v$version"
commit=$(git rev-parse HEAD)
check_main() {
  [[ -z "$(git status --porcelain)" && "$(git rev-parse HEAD)" == "$commit" &&
     "$(gh api "repos/$GH_REPO/commits/main" --jq .sha)" == "$commit" ]] || {
    echo 'Use a clean checkout of the latest main commit.' >&2
    exit 1
  }
}
if [[ ${1:-} == --publish ]]; then check_main; fi
bash scripts/build-macos.sh
build="$PWD/build-release-macos-arm64"
work=$(mktemp -d "$build/release.XXXXXX")
trap 'rm -rf "$work"' EXIT
mac=stream-share-macos-arm64.zip
cp "$build/packages/stream-share-$version-macos-arm64-preview.zip" "$work/$mac"
unzip -tq "$work/$mac"
[[ "$(unzip -Z1 "$work/$mac" | cut -d/ -f1 | LC_ALL=C sort -u)" == $'LICENSE.txt\nstream-share.plugin' ]]
unzip -p "$work/$mac" LICENSE.txt | cmp - "$build/LICENSE.txt"
if [[ ${1:-} != --publish ]]; then
  echo "Verified local ZIP for $tag. No files uploaded."
  exit 0
fi

# Use the published source archive, since a replacement may retain the original tag.
[[ "$(gh release view "$tag" --json isDraft --jq .isDraft)" == false ]]
gh release download "$tag" -D "$work" -p "stream-share-$version-source.zip" \
  -p stream-share-windows-x64.zip -p 'stream-share-install-guide-*.pdf'
python3 tests/check-package-windows.py "$work/stream-share-windows-x64.zip"
python3 - "$work/stream-share-$version-source.zip" "$version" <<'PY'
from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile

prefix = f"stream-share-{sys.argv[2]}/"
files = subprocess.check_output(["git", "ls-files", "-z"]).decode().split("\0")[:-1]
with ZipFile(sys.argv[1]) as source:
    for name in files:
        if source.read(prefix + name).replace(b"\r\n", b"\n") != Path(name).read_bytes().replace(b"\r\n", b"\n"):
            sys.exit(f"Published source differs at {name}. Publish the Windows build first.")
PY
check_main
cd "$work"
shopt -s nullglob
shasum -a 256 *.zip *.pdf > SHA256SUMS.txt
gh release upload "$tag" "$mac" SHA256SUMS.txt --clobber
