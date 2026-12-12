#!/bin/bash
# 素の Debian (インストーラーで LXDE を選んだ状態) に deb を入れるところからの E2E
#   ./e2e/clean/run.sh [シナリオ...]     既定: tests/test_*.py のすべて
#   例: ./e2e/clean/run.sh fresh_install
# シナリオごとに lxde-clean イメージから新しいコンテナを作り、終わったら消す (KEEP=1 で残す)。
# イメージがなければ作る (作り直すときは REBUILD=1)。deb は dist/ の最新を使う (なければ作る)。
set -u
HERE=$(cd "$(dirname "$(realpath "$0")")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
IMAGE=lxde-clean

if [ "${REBUILD:-0}" = 1 ] || ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
    lock=${XDG_RUNTIME_DIR:-/tmp}/lxde-dev-build.lock
    ( flock 9; docker build -f "$HERE/Dockerfile" --build-arg UID="$(id -u)" --build-arg GID="$(id -g)" \
        -t "$IMAGE" "$ROOT/e2e" ) 9>"$lock" || exit 1
fi
ls "$ROOT"/dist/lxde-software_*_amd64.deb >/dev/null 2>&1 || "$ROOT/packaging/build-deb.sh" || exit 1

if [ $# -eq 0 ]; then
    set -- $(cd "$HERE/tests" && ls test_*.py | sed 's/^test_//; s/\.py$//')
fi

declare -A result
for s in "$@"; do
    c="lxde-clean-$s"
    echo "=== $s"
    docker rm -f "$c" >/dev/null 2>&1
    docker run -d --name "$c" --init --shm-size 1g -v "$ROOT:/work" "$IMAGE" >/dev/null || exit 1
    docker exec "$c" desktop_ready.sh 90 >/dev/null
    docker exec "$c" bash -c "cd /work/e2e/clean && python3 -m pytest -s tests/test_$s.py"
    result[$s]=$?
    [ "${KEEP:-0}" = 1 ] || docker rm -f "$c" >/dev/null
done

echo "=== 結果"
rc=0
for s in "$@"; do
    if [ "${result[$s]}" = 0 ]; then echo "PASS $s"; else echo "FAIL $s"; rc=1; fi
done
exit $rc
