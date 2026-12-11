#!/bin/bash
# 使い方: wait_window.sh <ウィンドウ名 正規表現> [タイムアウト秒=20]
#   表示されたウィンドウの ID を出力する。見つからなければ exit 1。
set -u
pat=$1 timeout=${2:-20}
for _ in $(seq $((timeout * 5))); do
    id=$(xdotool search --onlyvisible --name "$pat" 2>/dev/null | head -1)
    [ -n "$id" ] && { echo "$id"; exit 0; }
    sleep 0.2
done
echo "timeout waiting for window: $pat" >&2
exit 1
