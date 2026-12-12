#!/bin/sh
# Debian のクリーンなコンテナで deb パッケージをビルドし、dist/ に出力する。
#   packaging/build-deb.sh [suite]   (suite の既定は trixie)
set -eu
SUITE=${1:-trixie}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
IMAGE=lxde-software-deb-builder:$SUITE
mkdir -p "$ROOT/dist"

# ビルド依存を入れたイメージ (debian/control が変わったときだけ作り直される)
docker build -q -t "$IMAGE" --build-arg SUITE="$SUITE" \
  -f "$ROOT/packaging/Dockerfile" "$ROOT" >/dev/null

# .gitignore で除外していないファイルだけを渡す (src/・build/・dist/ などを含めない)
git -C "$ROOT" ls-files -z --cached --others --exclude-standard \
  | tar -C "$ROOT" --null -T - -cf - \
  | docker run --rm -i -v "$ROOT/dist:/out" "$IMAGE" sh -euc '
      mkdir -p /build/lxde-software && tar -C /build/lxde-software -xf -
      cd /build/lxde-software
      dpkg-buildpackage -us -uc -b
      cd /build
      echo "== lintian"
      # error と warning があれば失敗させる (info・pedantic は表示だけ)
      lintian --info --display-info --pedantic --fail-on error,warning ./*.changes
      cp ./*.deb ./*.buildinfo ./*.changes /out/
      chown -R '"$(id -u):$(id -g)"' /out'
ls -l "$ROOT"/dist/*.deb
