#!/bin/bash
# 使い方: screenshot.sh [出力パス | -w <ウィンドウ名>]
#   画面全体 (または指定ウィンドウ) を PNG で保存し、保存パスを標準出力に出す。
#   既定の保存先: $ARTIFACTS/shots/shot-<時刻>.png  (ホスト側: e2e/artifacts/shots/)
set -eu
win=root
if [ "${1:-}" = "-w" ]; then
    id=$(xdotool search --onlyvisible --name "$2" | head -1)
    [ -n "$id" ] || { echo "window not found: $2" >&2; exit 1; }
    win=$id; shift 2
fi
out="${1:-${ARTIFACTS:-/tmp}/shots/shot-$(date +%Y%m%d-%H%M%S-%3N).png}"
mkdir -p "$(dirname "$out")"
import -display "${DISPLAY:-:1}" -window "$win" "$out"
echo "$out"
