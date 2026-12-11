#!/bin/bash
# 使い方: click.sh <x> <y> [button=1] [--double]
#   button: 1=左 2=中 3=右 4/5=ホイール上/下
set -eu
[ $# -ge 2 ] || { echo "usage: click.sh x y [button] [--double]" >&2; exit 2; }
x=$1 y=$2 btn=${3:-1} rep=1
[ "${4:-}" = "--double" ] && rep=2
xdotool mousemove --sync "$x" "$y" click --repeat "$rep" --delay 80 "$btn"
