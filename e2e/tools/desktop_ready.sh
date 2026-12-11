#!/bin/bash
# 使い方: desktop_ready.sh [タイムアウト秒=60]
#   start.sh がデスクトップ起動を完了するまで待つ。
timeout=${1:-60}
for _ in $(seq $((timeout * 5))); do
    [ -e "$XDG_RUNTIME_DIR/desktop-ready" ] && { echo ready; exit 0; }
    sleep 0.2
done
echo "desktop not ready (see \$ARTIFACTS/session/*.log)" >&2
exit 1
