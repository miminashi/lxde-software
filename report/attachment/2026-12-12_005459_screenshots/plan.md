# 詳細ページへのスクリーンショット表示の追加プラン

## Context

ユーザーから、アプリ詳細ページにスクリーンショットも表示したいという要望があった。調べて分かったこと:

- DEP-11 のスクリーンショットは、すべて `MediaBaseUrl` 配下のリモート画像になっている (サムネイル数種 + 元画像 `source-image`)。`appstreamcli get --details` を見ると、AppStream 1.0 が URL を絶対 URL に解決済みで、`as_image_get_url()` から完全な URL が得られる。2,515 件中 883 件にスクリーンショットがある
- したがって HTTP でのダウンロードが必要になる。コンテナには `libsoup-3.0-0` と `glib-networking` があるが、開発パッケージ `libsoup-3.0-dev` は入っていない (候補 3.6.5)。本家 gnome-software も libsoup を使っている (`src/gnome-software/src/gs-screenshot-image.c`)
- **Debian trixie 固有の問題**: カタログ (2025-08-08 版) にある URL は、サンプルを調べた限りすべて 404 だった。appstream.debian.org のメディアが別のハッシュで作り直されていて、カタログと一致していない。ホストの Ubuntu noble のカタログでは、サンプル 7 件のうち 5 件が 200 だった。そのためアプリは 404 を前提に、取得できないことを分かるように表示する必要がある。E2E はローカルの画像サーバで検証する

## 変更内容

### 1. ビルド依存

- `e2e/Dockerfile`: `libsoup-3.0-dev` を追加し、`./e2e/dev.sh up` で再ビルドする (約 15 分。noVNC の公開設定は変わらない)。作り直した後、`lxde-software-manual` を起動し直す
- `meson.build`: `libsoup = dependency('libsoup-3.0')` を追加する。`app/meson.build` に `ls-screenshots.c` と libsoup を加える

### 2. 新規 `app/ls-screenshots.[ch]` (GtkBox のサブクラス)

- `ls_screenshots_set_component(self, cpt)`: `as_component_get_screenshots_all()` から画像のもの (`AS_SCREENSHOT_MEDIA_KIND_IMAGE`) だけを取り出し、横スクロールの帯に並べる (高さ約 220px)。スクリーンショットが 1 枚もなければ、帯ごと非表示にする
- 各サムネイル: `as_screenshot_get_image(scr, 400, 225, 1)` で近いサイズの画像を選ぶ。読み込み中はスピナーを出し、取得できたら画像に、失敗したら「取得できませんでした」の表示にする。キャプションはツールチップと accessible name に入れる
- クリック (GtkButton で包む) すると拡大表示のダイアログを開く。`source-image` (なければ最大のサムネイル) を取得し、ウィンドウに収まるサイズに縮小して表示する
- ダウンロードは、共有の `SoupSession` で `soup_session_send_and_read_async()` を使う。HTTP ステータスが 200 以外なら失敗とし、`gdk_pixbuf_loader` で読み込む
- ディスクキャッシュ: `$XDG_CACHE_HOME/lxde-software/screenshots/<URL の SHA1>` に保存し、キャッシュがあればダウンロードしない。失敗はメモリ上だけで覚え、同じ実行中には再試行しない
- アプリを切り替えたら `GCancellable` で前のダウンロードを止める。古い結果がウィジェットに反映されないようにする
- E2E と支援技術向け: 各サムネイルの accessible name を「スクリーンショット N」にし、description に状態 (`loading` / `loaded` / `error`) を入れる

### 3. 詳細ページへの組み込み (`app/ls-details.c`)

- ヘッダと説明文の間に `LsScreenshots` を置き、`ls_details_set_component()` から `ls_screenshots_set_component()` を呼ぶ

## E2E テスト (`e2e/tests/test_app_lxde_software.py`)

Debian の実カタログの URL は 404 なので、ローカルの仕組みで検証する。

- module スコープの fixture (アプリ起動前に用意し、終了時に片付ける)
  - ImageMagick (`convert`) で 2 枚のテスト画像を作り、`python3 -m http.server` を 127.0.0.1:8765 で起動する
  - テスト用の metainfo `/usr/share/metainfo/lxde-software-e2e.metainfo.xml` を `sudo` で置く (desktop-application、pkgname `lxde-software-e2e-fixture`、名前 `LS E2E Screenshots`)。スクリーンショットは 3 件: 存在する画像 2 件と、404 になる URL 1 件
- `test_screenshots_loaded`: fixture のアプリを検索して詳細を開く。スクリーンショット 1・2 が `loaded`、3 が `error` になり、アプリは落ちない
- `test_screenshot_viewer`: スクリーンショット 1 をクリックすると拡大ダイアログが開き、閉じるボタンで閉じる
- `test_screenshots_unavailable`: galculator (実カタログ、404) の詳細を開いても落ちず、`error` 表示になる
- 既存のテストは変えない (検索・インストールなどは galculator のまま)

## 記録

- `report/` にレポートを書く (Debian のメディアが 404 になる調査結果、実装内容、E2E の結果、スクリーンショット)。プランファイルを添付する

## 検証

1. コンテナ内で `ninja -C build` が警告なしで通る
2. `./e2e/dev.sh test` で全件 PASS (環境 8 + アプリ 13)
3. fixture アプリの詳細・拡大ダイアログ・galculator の詳細のスクリーンショットを Read で目視する
4. `~/.cache/lxde-software/screenshots/` にキャッシュが作られ、2 回目はダウンロードしないことをログで確かめる
5. noVNC (`http://10.1.6.1:6080/vnc.html?autoconnect=1&resize=scale`) で `lxde-software-manual` が起動していることを確かめる
