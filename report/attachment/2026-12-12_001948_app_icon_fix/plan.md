# アプリアイコン表示の修正プラン

## Context

lxde-software の一覧・詳細で、すべてのアプリが汎用の歯車アイコンになっている。調べると原因は環境側にあった。

- Debian の DEP-11 では、各アプリのアイコンは `cached` (ローカルの PNG、48/64/128px) と `remote` (URL) で記述されている
- アイコンの tar (`icons-48x48.tar` 等) は、`/etc/apt/apt.conf.d/50appstream` で `DefaultEnabled "false"` になっていて、apt update でダウンロードされない。そのため `/var/lib/swcatalog/icons/` が存在しない
- Debian では `apt-config-icons` パッケージがこれを有効にする。本家 gnome-software も `gnome-software-plugin-deb` → `apt-config-icons` の依存でアイコンを取得している (コンテナの `apt-cache` で確認)

目的は、Debian の標準的な仕組みでアイコンキャッシュを取得し、アプリが適切なサイズのアイコンを選んで表示すること。

## 変更内容

### 1. E2E 環境: アイコンキャッシュを取得する (`e2e/Dockerfile`)

- パッケージ一覧に `apt-config-icons` (48/64px) と `apt-config-icons-large` (128px、詳細ページの 96px 用) を追加する
- 既存の最後の `apt-get update` で tar がダウンロードされ、AppStream の apt フックによって `/var/lib/swcatalog/icons/debian-trixie-main/<W>x<H>/` に展開される
- `./e2e/dev.sh up` で再ビルドする (compose の bind は `${NOVNC_BIND:-0.0.0.0}` のままなので noVNC の公開は変わらない)。作り直した後、手動確認用の `lxde-software-manual` を起動し直す

### 2. アプリ: 適切なサイズのアイコンを選ぶ (`app/ls-app-row.c`)

いまの `ls_app_icon_new()` は、アイコン配列の先頭から試して最初に見つかったものを使う。これを次のように変える。

- `cached` アイコンの候補から、要求サイズ以上で最小のもの (一覧 48px → 48 か 64、詳細 96px → 128) を選ぶ。なければ最大のものを選ぶ。`as_icon_get_scale()` が 2 以上なら `64x64@2` のようなディレクトリも探す
- パスの解決は既存の `find_cached_icon()` を流用し、ディレクトリ名に scale を加える。`as_icon_get_filename()` が絶対パスならそれを優先する (既存処理)
- `stock` → テーマから探す処理と、汎用アイコンへのフォールバックは今のまま残す
- アイコンの取得元 (`cached` / `stock` / `theme` / `generic`) を、GtkImage の accessible description に入れる。E2E で検証でき、デバッグにも使える

### 3. 記録

- `report/` に修正レポートを書く (原因、変更点、E2E の結果、修正前後のスクリーンショット)
- 前回のレポートの「残っている課題」にあるアイコンの項目は、新しいレポートで解消を記録する
- 実行時に `apt-config-icons` を推奨パッケージとする旨をレポートに書く (本家 gnome-software と同じ扱い)

## E2E テストの追加 (`e2e/tests/test_app_lxde_software.py`)

- `test_search` の後に `test_icons` を追加する: `galculator` の行のアイコン (role `icon` / `image`) の description が `generic` ではない
- 詳細ページでも同じことを確かめる
- アイコンキャッシュのディレクトリ (`/var/lib/swcatalog/icons/*/64x64`) が存在することも確かめる (環境側の前提が崩れたときに原因が分かるように)

## 検証

1. `./e2e/dev.sh exec ls /var/lib/swcatalog/icons/` でアイコンが展開されていることを確認する
2. `./e2e/dev.sh exec appstreamcli get galculator.desktop` の Icon とファイルの実在を確認する
3. `./e2e/dev.sh test` で全件 (環境 8 + アプリ 9) が PASS する
4. カテゴリ一覧・検索・詳細のスクリーンショットを Read で目視し、実際のアプリアイコンが出ていることを確かめる
5. noVNC (`http://10.1.6.1:6080/vnc.html?autoconnect=1&resize=scale`) で `lxde-software-manual` が起動していることを確かめる
