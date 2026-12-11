#!/bin/bash
# コンテナ起動時: system bus → Xvfb → session bus → LXDE → x11vnc → noVNC
set -u

LOGDIR="${ARTIFACTS:-/tmp}/session"
mkdir -p "$LOGDIR"
READY="$XDG_RUNTIME_DIR/desktop-ready"
rm -f "$READY" /tmp/.X1-lock /tmp/.X11-unix/X1 "$XDG_RUNTIME_DIR/bus"

log() { echo "[start.sh] $(date '+%H:%M:%S') $*"; }

wait_for() {  # wait_for <秒> <説明> <コマンド...>
    local timeout=$1 what=$2; shift 2
    for _ in $(seq $((timeout * 10))); do
        "$@" >/dev/null 2>&1 && { log "$what: ok"; return 0; }
        sleep 0.1
    done
    log "$what: TIMEOUT"; return 1
}

# 1. system bus (PackageKit / polkit は D-Bus activation で起動される)
sudo rm -f /run/dbus/pid /run/dbus/system_bus_socket
sudo dbus-daemon --system --fork
wait_for 10 "system bus" test -S /run/dbus/system_bus_socket

# 2. Xvfb
Xvfb :1 -screen 0 "$SCREEN_GEOMETRY" -nolisten tcp -s 0 >"$LOGDIR/xvfb.log" 2>&1 &
wait_for 15 "Xvfb" xdpyinfo -display :1 || exit 1

# 3. session bus (固定アドレス。docker exec 側も ENV で同じアドレスを参照する)
dbus-daemon --session --address="$DBUS_SESSION_BUS_ADDRESS" --nofork --nopidfile \
    >"$LOGDIR/dbus-session.log" 2>&1 &
wait_for 10 "session bus" test -S "$XDG_RUNTIME_DIR/bus" || exit 1

# 4. LXDE (lxsession + openbox + lxpanel + pcmanfm)
# light-locker (画面ロック) は自動起動しない (lxpolkit は Dockerfile で無効化済み)
mkdir -p "$HOME/.config/autostart"
for f in light-locker; do
    printf '[Desktop Entry]\nType=Application\nName=%s\nHidden=true\n' "$f" \
        >"$HOME/.config/autostart/$f.desktop"
done
unset NO_AT_BRIDGE
startlxde >"$LOGDIR/lxde.log" 2>&1 &
LXDE_PID=$!
wait_for 30 "lxpanel" xdotool search --class lxpanel \
    || log "WARN: lxpanel window not detected"
# スクリーンセーバー / DPMS で画面が消えないようにする (セッション起動後に再設定)
xset s off s noblank -dpms

# 5. VNC (localhost のみ) → noVNC (6080)
x11vnc -display :1 -forever -shared -nopw -localhost -rfbport 5900 -quiet \
    >"$LOGDIR/x11vnc.log" 2>&1 &
websockify --web /usr/share/novnc 6080 localhost:5900 >"$LOGDIR/websockify.log" 2>&1 &
wait_for 15 "x11vnc" bash -c 'exec 3<>/dev/tcp/127.0.0.1/5900'

touch "$READY"
log "desktop ready. noVNC: http://localhost:6080/vnc.html?autoconnect=1&resize=scale"

# LXDE が落ちたらコンテナも終了させる (再起動は docker 側に任せる)
wait "$LXDE_PID"
log "LXDE session exited"
