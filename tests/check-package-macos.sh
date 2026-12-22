#!/bin/bash
set -euo pipefail

if [[ $# != 2 ]]; then
  echo "Usage: $0 /path/to/OBS.app /path/to/stream-share-preview.zip" >&2
  exit 2
fi
obs_app=$1
archive=$2
check_dir=$(mktemp -d "${TMPDIR:-/tmp}/stream-share-install.XXXXXX")
echo "Isolated installation and log: $check_dir"
unzip -q "$archive" -d "$check_dir/extracted"
bundle="$check_dir/extracted/stream-share.plugin"
codesign --verify --verbose=2 "$bundle"

config="$check_dir/home/Library/Application Support/obs-studio"
mkdir -p "$config/plugins"
ditto "$bundle" "$config/plugins/stream-share.plugin"
printf '[General]\nMacOSPermissionsDialogLastShown=1\nFirstRun=true\n' > "$config/global.ini"
printf '[General]\nFirstRun=true\n' > "$config/user.ini"

(
  unset OBS_PLUGINS_PATH OBS_PLUGINS_DATA_PATH
  export CFFIXED_USER_HOME="$check_dir/home"
  exec "$obs_app/Contents/MacOS/OBS" --multi --disable-shutdown-check --disable-missing-files-check --disable-updater
) > "$check_dir/obs.log" 2>&1 &
pid=$!
loaded=0
for ((i=0; i<45; i++)); do
  if grep -Fq '[Stream Share] Dock registered' "$check_dir/obs.log"; then
    loaded=1
    break
  fi
  if ! kill -0 "$pid" 2>/dev/null; then break; fi
  sleep 1
done
if [[ $loaded == 1 ]]; then sleep 3; fi
kill -INT "$pid" 2>/dev/null || true
for ((i=0; i<45; i++)); do
  if ! kill -0 "$pid" 2>/dev/null; then break; fi
  sleep 1
done
if kill -0 "$pid" 2>/dev/null; then kill -KILL "$pid" 2>/dev/null || true; fi
exit_status=0
wait "$pid" || exit_status=$?
grep -F '[Stream Share]' "$check_dir/obs.log" || true
if [[ $loaded != 1 || $exit_status != 0 ]] ||
   ! grep -Fq '[Stream Share] Dock removed on exit' "$check_dir/obs.log" ||
   [[ ! -d "$config/plugin_config/stream-share" ]]; then
  echo "Package installation failed (loaded=$loaded, exit=$exit_status)." >&2
  exit 1
fi
echo 'Package loaded from the standard plugin directory and OBS exited normally.'
