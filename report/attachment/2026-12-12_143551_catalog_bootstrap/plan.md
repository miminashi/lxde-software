# インストール直後でも一覧とアイコンが出るようにする

## Context

Debian の実機で deb をインストールして起動したところ、2 つの問題が出た。
- 「ゲーム」カテゴリが「見つかりませんでした」になる。`sudo apt update` をもう一度実行し、アプリを再起動したら一覧が出た
- アイコンが歯車 (汎用アイコン `application-x-executable`) のまま

どちらも、AppStream のカタログ (DEP-11) とアイコンのデータが取得されていないのが原因。これらは、`appstream` と `apt-config-icons` が入った後の `apt update` で初めて取得される。アイコンについては、推奨パッケージ (Recommends) の `apt-config-icons` が入っていない可能性が高い。

ユーザーの目標は、アプリをインストールする以外の作業なしで使えること。そこで、次の 2 つの対策を入れる。

調査で分かったこと (E2E コンテナ、trixie):
- `apt-config-icons` の中身は `/etc/apt/apt.conf.d/60icons` だけ (DEP-11 のアイコンを取得する設定)
- カタログとアイコンを `/var/lib/swcatalog/{yaml,icons}` に展開するのは、`appstream` の apt フック `APT::Update::Post-Invoke-Success` (`appstreamcli refresh --source=os`)。このフックは libapt-pkg の update 処理から呼ばれるので、PackageKit のキャッシュ更新 (`refresh_cache`) でも動くはず (実装時に実際に確かめる)
- polkit の `org.freedesktop.packagekit.system-sources-refresh` は、アクティブなセッションでは `allow_active=yes`。パスワードは聞かれない

## 変更内容

### 1. `apt-config-icons` を必須の依存にする (`debian/control`)

- Depends に `apt-config-icons` を追加する。`apt-config-icons-large` と認証エージェントは Recommends のまま

### 2. 起動時にカタログとアイコンが足りなければ、アプリが自分で取得する

- **判定** (新規 `app/ls-swcatalog.[ch]`。ファイルシステムだけを見る小さな関数):
  - `ls_swcatalog_needs_refresh()`: 次のどちらかなら TRUE
    - カタログがない: `/var/lib/swcatalog/yaml`・`/var/lib/swcatalog/xml`・`/usr/share/swcatalog/{yaml,xml}` のどこにもファイルがない
    - アイコンがない: `/var/lib/swcatalog/yaml` にカタログはあるのに、`/var/lib/swcatalog/icons` にサブディレクトリが 1 つもない
  - 取得を試すのは 1 日 1 回まで。前回の試行時刻を `~/.cache/lxde-software/catalog-refresh-stamp` の mtime で覚える。オフラインのときや、カタログを配信していないミラーのときに、毎回の起動で待たされないようにする
- **流れ** (`app/ls-window.c` の起動処理):
  1. いつもどおり、カタログ (`ls_catalog_load_async`) とインストール済み一覧を読み込む
  2. 読み込みが終わったときに `ls_swcatalog_needs_refresh()` を確かめる。TRUE なら、ローディング画面のまま表示を「アプリ情報を取得しています…」(進捗つき) にする。既存の `ls_backend_refresh_cache_async()` を `op_progress_cb` と同じ形で呼ぶ。`self->op = OP_REFRESH_CACHE` にして、ほかの操作と重ならないようにする
  3. 成功したら、カタログを読み直してから一覧を表示する。読み直しには、`app/ls-catalog.c` に `ls_catalog_reload_async()` を追加する (新しい `AsPool` を作って読み込み、入れ替える)
  4. 失敗したら、既存の `show_error()` で「アプリ情報を取得できませんでした」と出し、手元にあるカタログで表示を続ける
- **空のときの表示**: カタログにアプリが 1 件もないとき (取得に失敗した場合など) は、「見つかりませんでした」ではなく「アプリ情報がありません。ネットワーク接続を確認して、アプリを起動し直してください」と出す (`app/ls-window.c` の `empty_label`)

### 3. README

- インストール手順の「もう一度 `apt update`」を削除する。代わりに、初回の起動時にアプリがアプリ情報を取得すること (時間がかかること) を書く

### 4. E2E テスト

- 新規 `e2e/tests/test_catalog_bootstrap.py` (アプリのテストより前に実行される名前にして、独立した fixture でアプリを起動する):
  1. カタログとアイコンを消して、インストール直後の状態にする。消すものは `/var/lib/swcatalog/yaml/*`・`/var/lib/swcatalog/icons/*`・`/var/lib/apt/lists/*dep11*`・AppStream のキャッシュ (`/var/cache/swcatalog/cache/*` と `~/.cache/appstream`) と、上の stamp ファイル
  2. アプリを起動し、「アプリ情報を取得しています」が表示されることを確かめる
  3. その後、galculator が検索で見つかり、アイコンの取得元が `cached` になることを確かめる
  4. teardown: 失敗したときに備えて `sudo apt-get update` を実行し、カタログを元に戻す
- 既存のテストはすべてそのまま通ること

### 5. 記録

- deb を作り直し (`packaging/build-deb.sh`)、`dpkg -I` で依存を確かめる
- レポート `report/<ts>_catalog_bootstrap.md` を書き、プランファイルを添付する
- Git 運用ルールに従ってコミットする。push はユーザーの指示を待つ

## 検証

1. コンテナ内で `ninja -C build` が警告なしで通る
2. まず手動で、カタログとアイコンを消してから `pkcon refresh` を実行し、`/var/lib/swcatalog/{yaml,icons}` が元に戻ることを確かめる (PackageKit 経由でもフックが動くことの確認)
3. `./e2e/dev.sh test` で全件 PASS (新しい bootstrap テストを含む)
4. 消した状態からアプリを起動した画面を目視する。取得中の表示と、その後にアイコンつきで一覧が出ること
5. 作り直した deb の Depends に `appstream` と `apt-config-icons` が入っている。lintian の指摘がない
