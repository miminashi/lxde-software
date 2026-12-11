# Debian stable でスクリーンショットを表示するための最新カタログ取得 (アプリ側の補完)

## Context

主な配布先は Debian stable (trixie)。trixie で apt が取得するミラーの DEP-11 カタログ (2025-08-08 版) は古いハッシュを指したままで、スクリーンショットの URL がほぼすべて 404 になる。配布元 `appstream.debian.org/data/<suite>/<component>/Components-<arch>.yml.gz` の最新カタログ (2026-11-21 版、約 8MB) は正しい URL を指していて、差し替えると表示できることを検証済み (`report/2026-12-12_011107_debian_latest_catalog_screenshot_check.md`)。

ユーザーの要望は、アプリをインストールする以外の作業なしにスクリーンショットまで表示されること。約 8MB のダウンロードは許容するとの判断。そこで、アプリが最新カタログを自分で取得し、スクリーンショットの URL の引き直しだけに使う。検索・アイコン・パッケージ情報は今のシステムのカタログのままにし、二重管理を避ける。

前提: セッション 60bcb065 (e2e-docker-build-speedup) が E2E コンテナのビルドを高速化している。完了を待ってから着手する。完了は SendMessage の `notify_when_idle` で受け取り、本人に終わったかを問い合わせて確かめる。

## 変更内容

### 1. 新規 `app/ls-net.[ch]`: 共有の HTTP セッション

- `ls-screenshots.c` の `get_session()` をここへ移し、`ls_net_get_session()` として両方のモジュールから使う

### 2. 新規 `app/ls-media-catalog.[ch]`: 最新カタログの取得と索引

- シングルトン `ls_media_catalog_get_default()`
- `ls_media_catalog_lookup_async(self, cpt, cancellable, cb, data)` / `_finish()`: コンポーネントのスクリーンショット (AsScreenshot の配列) を返す。対象外か見つからなければ NULL を返し、呼び出し側は元のカタログの情報を使う
- 対象の判定: `as_component_get_origin()` が `debian-<suite>-<component>` の形のもの (例 `debian-trixie-main`)。最後の `-` で component を分ける。Ubuntu など他の origin では何もしない (Ubuntu は今のままでほぼ表示できる)
- URL: `<base>/<suite>/<component>/Components-<arch>.yml.gz`。base は既定で `https://appstream.debian.org/data`、環境変数 `LS_MEDIA_CATALOG_URL` で上書きできる (テスト用)。arch は `dpkg --print-architecture` で起動中に 1 回だけ求める (失敗したら `amd64`)
- キャッシュ: `$XDG_CACHE_HOME/lxde-software/catalogs/<suite>-<component>-<arch>.yml.gz`。7 日以内ならそのまま使う。古ければ `If-Modified-Since` 付きで取得し直し、304 なら日付だけ更新する。ネットワークに失敗したら、古いキャッシュでも使う
- 解析は GTask のワーカースレッドで行う: `GZlibDecompressor` で展開し、`as_metadata_parse_bytes(…, AS_FORMAT_KIND_YAML)` (format style は CATALOG) で読み、ID → スクリーンショット配列のハッシュ表だけを残す。1 回の実行でカタログごとに 1 回だけ解析し、同時の問い合わせは同じ読み込みを待つ
- `MediaBaseUrl` が画像 URL に反映されることを実装時に確かめる。反映されなければ `as_metadata_get_media_baseurl()` を前に付ける
- 処理時間とメモリ使用量 (RSS) を測ってレポートに書く

### 3. `app/ls-screenshots.c` の変更

- `ls_screenshots_set_component()`: Debian のコンポーネントなら、帯に読み込み中の表示を出して `ls_media_catalog_lookup_async()` を呼ぶ。結果があればそれを、なければコンポーネント自身のスクリーンショットを使う。アプリを切り替えたときの取り消しは、既存の `GCancellable` の仕組みに乗せる
- サムネイルの選び方 (ぼやけの改善): 幅 400 以上のサムネイルのうち最小のものを使い、なければ元画像 (`source`) を縮小して使う
- すべてのサムネイルが取得できなかったら、帯ごと隠す

### 4. E2E テスト (`e2e/tests/test_app_lxde_software.py`)

- `test_screenshots_unavailable` を `test_screenshots_debian_latest_catalog` に置き換える: 元の古いカタログのコンテナで、galculator のスクリーンショットがすべて `loaded` になる (appstream.debian.org に接続できなければ skip)。キャッシュファイルができていることも確かめる
- `test_screenshots_all_failed_hidden` を追加する: fixture に、スクリーンショットがすべて 404 になる 2 つめのコンポーネントを加え、その詳細では「スクリーンショット N」が表示されないことを確かめる
- 既存の fixture テスト (loaded 2 件・error 1 件、拡大表示) はそのまま通る (local metainfo は origin が debian ではないので対象外)

### 5. 記録

- レポート `report/<ts>_debian_screenshot_catalog_fallback.md` を書く (設計、処理時間・メモリ・ダウンロード量、E2E の結果、画面)。プランファイルを添付する
- Git 運用ルールに従ってコミットする

## 検証

1. コンテナ内で `ninja -C build` が警告なしで通る
2. `./e2e/dev.sh test` で全件 PASS
3. 元の (古い) カタログのコンテナで、galculator の詳細の画面を Read で目視する。実際のスクリーンショットが鮮明に出ていること
4. `~/.cache/lxde-software/catalogs/` に約 8MB のファイルができる。2 回目の起動ではダウンロードしないことを `G_MESSAGES_DEBUG=all` のログで確かめる
5. noVNC で `lxde-software-manual` を起動し直し、ユーザーが触れる状態にする
