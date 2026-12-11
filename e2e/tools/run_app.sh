#!/bin/bash
# 使い方: run_app.sh [オプション] [--] <binary> [args...]
#   アプリをバックグラウンドで起動し、ウィンドウ出現を待って位置・サイズを固定する。
#
# オプション:
#   --gdb               gdb 経由で起動。クラッシュ時のバックトレースを <name>-gdb.log に保存
#   --strace            strace -f 経由で起動。<name>-strace.log に保存
#   --geometry X,Y,W,H  ウィンドウ位置・サイズ (既定 0,0,1024,700)
#   --name NAME         ログ名 (既定: binary の basename)
#   --no-wait           ウィンドウ出現を待たない
#   --timeout SEC       ウィンドウ待ちのタイムアウト (既定 20)
#
# 出力: $ARTIFACTS/logs/<name>.log (stdout/stderr), <name>.pid
# 終了: stop_app.sh <name>
set -u
mode=plain geom=0,0,1024,700 name="" wait=1 timeout=20
while [ $# -gt 0 ]; do
    case $1 in
        --gdb) mode=gdb ;;
        --strace) mode=strace ;;
        --geometry) geom=$2; shift ;;
        --name) name=$2; shift ;;
        --no-wait) wait=0 ;;
        --timeout) timeout=$2; shift ;;
        --) shift; break ;;
        -*) echo "unknown option: $1" >&2; exit 2 ;;
        *) break ;;
    esac
    shift
done
[ $# -ge 1 ] || { echo "usage: run_app.sh [--gdb|--strace] [--geometry X,Y,W,H] <binary> [args]" >&2; exit 2; }

name=${name:-$(basename "$1")}
logdir="${ARTIFACTS:-/tmp}/logs"
mkdir -p "$logdir"
log="$logdir/$name.log"
unset NO_AT_BRIDGE
# GTK の CRITICAL で止めたい場合は G_DEBUG=fatal-criticals を付けて呼ぶ

case $mode in
    plain)
        setsid "$@" >"$log" 2>&1 </dev/null & ;;
    gdb)
        log="$logdir/$name-gdb.log"
        setsid gdb -q -batch \
            -ex "set pagination off" -ex "set confirm off" \
            -ex "set debuginfod enabled off" -ex "set disable-randomization off" \
            -ex run -ex "echo \n===== BACKTRACE =====\n" -ex "bt full" \
            -ex "echo \n===== ALL THREADS =====\n" -ex "thread apply all bt" \
            --args "$@" >"$log" 2>&1 </dev/null & ;;
    strace)
        setsid strace -f -tt -o "$logdir/$name-strace.log" "$@" >"$log" 2>&1 </dev/null & ;;
esac
pid=$!
echo "$pid" >"$logdir/$name.pid"
echo "pid=$pid log=$log"
[ "$mode" = strace ] && echo "strace=$logdir/$name-strace.log"
[ $wait = 1 ] || exit 0

# 起動したプロセス (gdb/strace 配下の子孫も含む) の PID 一覧
descendants() {
    local p=$1; echo "$p"
    for c in $(pgrep -P "$p"); do descendants "$c"; done
}

for _ in $(seq $((timeout * 5))); do
    kill -0 "$pid" 2>/dev/null || { echo "process exited before showing a window (see $log)" >&2; exit 1; }
    pids=" $(descendants "$pid" | tr '\n' ' ') "
    # wmctrl -lp: <winid> <desktop> <pid> <host> <title>
    wid=$(wmctrl -lp | awk -v pids="$pids" 'index(pids, " " $3 " ") {print $1; exit}')
    if [ -n "$wid" ]; then
        wmctrl -i -r "$wid" -b remove,maximized_vert,maximized_horz
        wmctrl -i -r "$wid" -e "0,$geom"
        wmctrl -i -a "$wid"
        sleep 0.3
        echo "window=$wid title=\"$(xdotool getwindowname "$wid")\" geometry=$geom"
        exit 0
    fi
    sleep 0.2
done
echo "timeout: no window for pid $pid (see $log)" >&2
exit 1
