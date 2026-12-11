#!/bin/bash
# 使い方:
#   type.sh "文字列"            フォーカス中のウィンドウへ文字列入力
#   type.sh --key <keysym>...   キー送信 (例: Return, ctrl+a, alt+F4, Tab)
# 注意: xdotool type は非 ASCII 文字 (日本語等) を一時的なキーマップ変更で送るため、
#       アプリによっては取りこぼす。日本語入力は AT-SPI の EditableText を推奨 (lib/e2e.py)。
set -eu
if [ "${1:-}" = "--key" ]; then
    shift
    xdotool key --clearmodifiers --delay 50 "$@"
else
    xdotool type --clearmodifiers --delay 30 -- "$*"
fi
