#!/bin/bash
# ホスト側ラッパー: ./e2e/dev.sh <command>
#   up        イメージをビルドしてコンテナを起動し、デスクトップ起動を待つ
#   down      コンテナを停止・削除
#   rebuild   ベースイメージを更新して再ビルドし、コンテナを作り直す (パッケージ等をクリーンに戻す)
#             キャッシュは使う。全レイヤーを作り直すときは rebuild --no-cache
#   shell     コンテナ内で bash
#   exec ...  コンテナ内でコマンド実行 (例: ./e2e/dev.sh exec a11y_tree.py)
#   shot      スクリーンショットを撮り、ホスト側のパスを出力
#   test ...  E2E テスト (pytest) を実行
#   logs      start.sh のログ
set -eu
SELF=$(realpath "$0")   # 下で cd するので、相対パスで起動されても参照できるようにする
cd "$(dirname "$SELF")"
export HOST_UID=$(id -u) HOST_GID=$(id -g)
C=lxde-dev
dx() { docker exec -i "$C" "$@"; }
# ビルドは同時に走らせない (HDD では I/O を奪い合ってどちらも遅くなる)
build() {
    local lock=${XDG_RUNTIME_DIR:-/tmp}/lxde-dev-build.lock
    exec 9>"$lock"
    flock -n 9 || { echo "別のビルドの完了を待っています ($lock)" >&2; flock 9; }
    docker compose build "$@"
    exec 9>&-
}

case ${1:-help} in
    up)      build; docker compose up -d; dx desktop_ready.sh 90
             echo "noVNC: http://localhost:6080/vnc.html?autoconnect=1&resize=scale" ;;
    down)    docker compose down ;;
    rebuild) shift; docker compose down; build --pull "$@"; "$SELF" up ;;
    shell)   docker exec -it "$C" bash ;;
    exec)    shift; dx "$@" ;;
    shot)    p=$(dx screenshot.sh "${@:2}"); echo "${p/#\/work/$(cd .. && pwd)}" ;;
    test)    shift; dx bash -c 'cd /work/e2e && python3 -m pytest "$@"' _ "$@" ;;
    logs)    docker logs "$C" ;;
    *)       sed -n '2,11p' "$SELF" ;;
esac
