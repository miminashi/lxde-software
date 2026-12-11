#!/bin/bash
# ホスト側ラッパー: ./e2e/dev.sh <command>
#   up        イメージをビルドしてコンテナを起動し、デスクトップ起動を待つ
#   down      コンテナを停止・削除
#   rebuild   イメージを再ビルドしてコンテナを作り直す (パッケージ等をクリーンに戻す)
#   shell     コンテナ内で bash
#   exec ...  コンテナ内でコマンド実行 (例: ./e2e/dev.sh exec a11y_tree.py)
#   shot      スクリーンショットを撮り、ホスト側のパスを出力
#   test ...  E2E テスト (pytest) を実行
#   logs      start.sh のログ
set -eu
cd "$(dirname "$0")"
export HOST_UID=$(id -u) HOST_GID=$(id -g)
C=lxde-dev
dx() { docker exec -i "$C" "$@"; }

case ${1:-help} in
    up)      docker compose up -d --build; dx desktop_ready.sh 90
             echo "noVNC: http://localhost:6080/vnc.html?autoconnect=1&resize=scale" ;;
    down)    docker compose down ;;
    rebuild) docker compose down; docker compose build --no-cache; "$0" up ;;
    shell)   docker exec -it "$C" bash ;;
    exec)    shift; dx "$@" ;;
    shot)    p=$(dx screenshot.sh "${@:2}"); echo "${p/#\/work/$(cd .. && pwd)}" ;;
    test)    shift; dx bash -c 'cd /work/e2e && python3 -m pytest "$@"' _ "$@" ;;
    logs)    docker logs "$C" ;;
    *)       sed -n '2,12p' "$0" ;;
esac
