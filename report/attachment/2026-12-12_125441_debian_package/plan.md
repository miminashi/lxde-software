# Debian 向け deb パッケージの作成

## Context

主な配布先は Debian stable (trixie)。利用者が `apt install ./lxde-software_*.deb` だけで使い始められるように、deb パッケージを作る。リポジトリには、まだ `debian/` ディレクトリがない。

ビルドは meson で、インストールされるのは `/usr/bin/lxde-software` と `data/lxde-software.desktop` の 2 つ。実行時に必要なもので、共有ライブラリ以外のもの:
- PackageKit デーモン (`packagekit`)。インストール・削除・更新に使う
- DEP-11 のアイコン (`apt-config-icons` / `apt-config-icons-large`)。これがないとアイコンが汎用のものになる (アイコン修正のレポートで確認済み)

## 変更内容

### 1. `debian/` (ネイティブパッケージ、`3.0 (native)`、バージョン 0.1.0)

- `debian/control`:
  - Source / Package は `lxde-software`、Section は `admin`、`Rules-Requires-Root: no`、Standards-Version は trixie の最新
  - Build-Depends: `debhelper-compat (= 13)`、`meson`、`pkgconf`、`libgtk-3-dev`、`libappstream-dev`、`libpackagekit-glib2-dev`、`libsoup-3.0-dev`
  - Depends: `${shlibs:Depends}`、`${misc:Depends}`、`packagekit`
  - Recommends: `apt-config-icons`、`apt-config-icons-large`、`polkit` の認証エージェント (LXDE では `lxpolkit`)
  - Maintainer: git の作者情報と同じ `miminashi <…>` (このリポジトリのコミット作者)
- `debian/rules`: `dh $@` のみ (dh が meson を自動で使う)
- `debian/changelog`: `0.1.0` (unstable ではなく `trixie`)
- `debian/copyright`: DEP-5 形式、GPL-2.0-or-later (`meson.build` の license に合わせる)
- `debian/source/format`: `3.0 (native)`

### 2. 付随するデータ (lintian の警告を減らし、ソフトウェアセンターから見えるようにする)

- `data/lxde-software.metainfo.xml` を追加する: 名前・紹介文 (ja 訳つき)・説明・ライセンス・launchable。`appstreamcli validate` を通す
- `data/lxde-software.1` を追加する: 短い man ページ
- ルートの `meson.build` で、上の 2 つを `share/metainfo` と `share/man/man1` へインストールする

### 3. ビルドスクリプト `packaging/build-deb.sh`

- 素の `debian:trixie` コンテナで、ビルド依存を入れてビルドする (E2E 環境に頼らず、クリーンな環境で再現できるようにする)
  1. `docker run --rm -v <repo>:/src:ro -v <repo>/dist:/out debian:trixie`
  2. コンテナ内で `git ls-files` に含まれるファイルだけをコピーする (`src/`・`build/` などは含めない)
  3. `apt-get build-dep` 相当 (`mk-build-deps` か、control から依存を入れる)
  4. `dpkg-buildpackage -us -uc -b`
  5. `lintian` を実行し、成果物を `/out` へ置く
- 出力先 `dist/` は `.gitignore` に追加する

### 4. インストールした deb での E2E

- `e2e/tests/test_app_lxde_software.py` の `app_bin` fixture: 環境変数 `LS_APP_BIN` があれば、ソースからビルドせずにそのバイナリを使う
- E2E コンテナに `sudo apt install /work/dist/lxde-software_0.1.0_amd64.deb` で入れて、`LS_APP_BIN=/usr/bin/lxde-software ./e2e/dev.sh test` を実行する
- 確認後は `apt remove` で戻す (またはコンテナを rebuild する)

### 5. 記録

- レポート `report/<ts>_debian_package.md` を書く。内容は構成、ビルド手順、lintian の結果、deb の中身 (`dpkg -c`)、依存、E2E の結果。プランファイルを添付する
- Git 運用ルールに従ってコミットする (`dist/` の成果物はコミットしない)

## 検証

1. `packaging/build-deb.sh` で `dist/lxde-software_0.1.0_amd64.deb` ができる。lintian に error がない
2. `dpkg -c` で、バイナリ・desktop・metainfo・man が入っている。`dpkg -I` で依存が正しい
3. E2E コンテナで `apt install ./…deb` が依存込みで通る。メニュー (desktop ファイル) から起動できる
4. `LS_APP_BIN=/usr/bin/lxde-software ./e2e/dev.sh test` で全件 PASS
5. `appstreamcli validate data/lxde-software.metainfo.xml` が通る
