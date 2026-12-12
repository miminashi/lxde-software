#!/bin/sh
# バージョンが meson.build・debian/changelog・metainfo の 3 か所でそろっているかを確かめる。
#   packaging/check-version.sh          3 か所の一致だけを確かめる
#   packaging/check-version.sh v0.1.0   タグとも一致するかを確かめる
# 一致すればバージョンを出力して 0、そろっていなければ 1 で終わる。
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)

meson=$(sed -n "s/^ *version *: *'\([^']*\)'.*/\1/p" "$ROOT/meson.build" | head -n 1)
changelog=$(sed -n '1s/^[^ ]* (\([^)]*\)).*/\1/p' "$ROOT/debian/changelog")
metainfo=$(sed -n 's/.*<release [^>]*version="\([^"]*\)".*/\1/p' \
             "$ROOT/data/io.github.miminashi.LxdeSoftware.metainfo.xml" | head -n 1)

ok=1
for pair in "meson.build:$meson" "debian/changelog:$changelog" "metainfo:$metainfo"; do
    v=${pair#*:}
    if [ -z "$v" ]; then
        echo "${pair%%:*}: バージョンを読めません" >&2; ok=0
    elif [ "$v" != "$meson" ]; then
        echo "${pair%%:*}: $v (meson.build は $meson)" >&2; ok=0
    fi
done
if [ $# -ge 1 ] && [ "$1" != "v$meson" ]; then
    echo "タグ $1 がバージョン $meson と合いません (v$meson にする)" >&2; ok=0
fi
[ $ok = 1 ] || exit 1
echo "$meson"
