#!/bin/bash
set -euo pipefail

if [[ $# != 2 ]]; then
  echo "Usage: $0 /path/to/OBS.app /path/to/build-smoke" >&2
  exit 2
fi
obs_app="$1"
build_dir="$(cd "$2" && pwd)"
if [[ ! -x "$obs_app/Contents/MacOS/OBS" || ! -x "$build_dir/stream-share.plugin/Contents/MacOS/stream-share" ]]; then
  echo "OBS application or smoke-test plugin is missing" >&2
  exit 2
fi
smoke_root="$(mktemp -d "$build_dir/obs-smoke.XXXXXX")"
smoke_config="$smoke_root/Library/Application Support/obs-studio"
mkdir -p "$smoke_config/plugins"
ditto "$build_dir/stream-share.plugin" "$smoke_config/plugins/stream-share.plugin"
# Dismiss the first-run informational dialogs in the disposable configuration.
# No OS permissions are granted and no existing OBS profile is used.
printf '[General]\nMacOSPermissionsDialogLastShown=1\nFirstRun=true\n' > "$smoke_config/global.ini"
printf '[General]\nFirstRun=true\n' > "$smoke_config/user.ini"
if [[ -n ${STREAM_SHARE_SMOKE_LOCALE:-} ]]; then
  if [[ ! $STREAM_SHARE_SMOKE_LOCALE =~ ^[a-z]{2,3}-[A-Z]{2}$ ]]; then
    echo 'Invalid OBS test locale.' >&2
    exit 2
  fi
  printf 'Language=%s\n' "$STREAM_SHARE_SMOKE_LOCALE" >> "$smoke_config/user.ini"
  printf 'Language=%s\n' "$STREAM_SHARE_SMOKE_LOCALE" >> "$smoke_config/global.ini"
fi

run_check() {
  local reload="$1" log="$smoke_root/obs-$1.log" pid success=0 exit_status=0
  (
    export CFFIXED_USER_HOME="$smoke_root"
    export STREAM_SHARE_SMOKE_HOME="$smoke_root"
    unset OBS_PLUGINS_PATH OBS_PLUGINS_DATA_PATH
    if [[ ${STREAM_SHARE_SMOKE_LEAKS:-} == 1 && "$reload" == 0 ]]; then
      export MallocStackLogging=1
    fi
    if [[ "$reload" == 1 ]]; then
      export STREAM_SHARE_SMOKE_RELOAD=1
    else
      unset STREAM_SHARE_SMOKE_RELOAD
    fi
    exec "$obs_app/Contents/MacOS/OBS" --multi --disable-shutdown-check --disable-missing-files-check --disable-updater
  ) > "$log" 2>&1 &
  pid=$!
  # Cooldown, reader timeout and optional RTMP reconnect checks use real time.
  for ((i=0; i<90; i++)); do
    if grep -Fq "[Stream Share smoke] PASS (reload=$reload)" "$log"; then
      success=1
      break
    fi
    if grep -Eq '\[Stream Share smoke\] (FAIL|isolated configuration required)' "$log" || ! kill -0 "$pid" 2>/dev/null; then
      break
    fi
    sleep 1
  done
  if [[ "$success" == 1 && "${STREAM_SHARE_SMOKE_LEAKS:-}" == 1 && "$reload" == 0 ]]; then
    local leak_status=0 leak_log="$smoke_root/leaks-$reload.log"
    /usr/bin/leaks --noContent --fullStacks "$pid" > "$leak_log" 2>&1 || leak_status=$?
    echo "Memory leak scan exit=$leak_status: $leak_log"
    grep -E 'Process [0-9]+:|leaks for|total leaked|leaks cannot|cannot examine|unable to examine' "$leak_log" || true
  fi
  # Let pending Qt layout and initial OBS background work settle after the checks.
  if [[ "$success" == 1 ]]; then sleep 3; fi
  kill -INT "$pid" 2>/dev/null || true
  for ((i=0; i<45; i++)); do
    if ! kill -0 "$pid" 2>/dev/null; then break; fi
    sleep 1
  done
  if kill -0 "$pid" 2>/dev/null; then
    kill -KILL "$pid" 2>/dev/null || true
  fi
  wait "$pid" || exit_status=$?
  grep -E '\[Stream Share( smoke)?\]' "$log" || true
  if [[ "$success" != 1 || "$exit_status" != 0 ]] || ! grep -Fq '[Stream Share] Dock removed on exit' "$log"; then
    echo "OBS smoke check failed (reload=$reload, exit=$exit_status). See $log" >&2
    return 1
  fi
  if [[ "${STREAM_SHARE_SMOKE_EXIT_PENDING:-}" == 1 && "$reload" == 1 ]] &&
     ! grep -Fq '[Stream Share] Pending metadata request cancelled on shutdown' "$log"; then
    echo "Pending-request shutdown check failed. See $log" >&2
    return 1
  fi
}

run_check 0
run_check 1
echo "OBS smoke checks passed. Logs: $smoke_root"
