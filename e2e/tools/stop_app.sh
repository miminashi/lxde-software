#!/bin/bash
# 使い方: stop_app.sh <name>   run_app.sh で起動したアプリ (プロセスグループごと) を終了する
set -u
pidfile="${ARTIFACTS:-/tmp}/logs/$1.pid"
[ -f "$pidfile" ] || { echo "no pidfile: $pidfile" >&2; exit 1; }
pid=$(cat "$pidfile")
kill -TERM -- "-$pid" 2>/dev/null
for _ in $(seq 20); do kill -0 "$pid" 2>/dev/null || break; sleep 0.1; done
kill -KILL -- "-$pid" 2>/dev/null
rm -f "$pidfile"
echo "stopped $1 (pid $pid)"
