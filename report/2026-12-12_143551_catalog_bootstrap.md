# インストール直後でもアプリ一覧とアイコンを表示する対応レポート

- **実施日時**: 2026年12月12日 14:35 (JST)

## 添付ファイル

- [実装プラン](attachment/2026-12-12_143551_catalog_bootstrap/plan.md)
- 画面:
  - [アプリ情報の取得中](attachment/2026-12-12_143551_catalog_bootstrap/fetching.png)
  - [deb をインストールしただけの状態から起動した直後](attachment/2026-12-12_143551_catalog_bootstrap/deb-fresh-fetching.png)
  - [取得後の「ゲーム」カテゴリ (430 件、アイコンつき)](attachment/2026-12-12_143551_catalog_bootstrap/games-after-deb-install.png)

## 前提・目的

ユーザーが Debian の実機に deb をインストールしたところ、次の問題が出た。
- 「ゲーム」カテゴリが「見つかりませんでした」になった。`sudo apt update` を実行し、アプリを再起動したら一覧が出た
- その後も、アイコンが歯車 (汎用アイコン `application-x-executable`) のままだった

原因:
- AppStream のカタログ (DEP-11) とアイコンは、`appstream` と `apt-config-icons` が入った**後**の `apt update` で初めて取得され、`/var/lib/swcatalog/{yaml,icons}` に展開される
- 一覧が空だったのは、deb をインストールした後に `apt update` を実行していなかったため
- アイコンについては、推奨パッケージだった `apt-config-icons` が入らなかった可能性が高い

目的: アプリをインストールする以外の作業なしで、一覧もアイコンも出るようにする。

## 参照した過去のレポート

- [Debian 向け deb パッケージの作成レポート](2026-12-12_125441_debian_package.md)
- [アプリアイコン表示の修正レポート](2026-12-12_001948_app_icon_fix.md)

## 環境情報

- ホスト: Ubuntu 24.04.3 LTS (x86_64)、Docker
- E2E コンテナ `lxde-dev`: Debian 13 (trixie)、LXDE、PackageKit (apt バックエンド)、AppStream 1.0.5
- deb のビルド: `packaging/build-deb.sh` (`debian:trixie` ベースのイメージ)

## 調査結果

- `apt-config-icons` の中身は `/etc/apt/apt.conf.d/60icons` だけ。アイコンの取得を有効にする apt の設定
- カタログとアイコンを `/var/lib/swcatalog` に展開するのは、`appstream` の apt フック `APT::Update::Post-Invoke-Success` (`appstreamcli refresh --source=os`)
- **PackageKit のキャッシュ更新でもこのフックが動く**ことを確かめた。カタログ・アイコン・AppStream のキャッシュを消してから `pkcon refresh force` を実行すると、9.4 秒で `/var/lib/swcatalog/yaml` と `icons/debian-trixie-main` が元に戻り、`appstreamcli search galculator` で見つかるようになった
- polkit の `org.freedesktop.packagekit.system-sources-refresh` は、アクティブなセッションでは `allow_active=yes`。パスワードは聞かれない

## 対応内容

### 1. `apt-config-icons` を必須の依存にした (`debian/control`)

- Depends: `appstream`、`apt-config-icons`、`packagekit` (と共有ライブラリ)
- Recommends: `apt-config-icons-large`、`lxpolkit | polkit-1-auth-agent`

### 2. 起動時に足りなければ、アプリが自分で取得する

| ファイル | 内容 |
|---|---|
| `app/ls-swcatalog.[ch]` (新規) | `ls_swcatalog_needs_refresh()`: カタログがない (`/var/lib/swcatalog/{yaml,xml}`・`/usr/share/swcatalog/{yaml,xml}` が空)、または apt のカタログはあるのにアイコンがない (`/var/lib/swcatalog/icons` にサブディレクトリがない) なら TRUE。ただし、前回の試行から 1 日以内なら FALSE を返す (`~/.cache/lxde-software/catalog-refresh-stamp` の mtime で判定) |
| `app/ls-catalog.[ch]` | `ls_catalog_reload_async()`: 新しい `AsPool` で読み込み、成功したら入れ替える |
| `app/ls-window.c` | 起動時の読み込みが終わったら判定する。足りなければ、ローディング画面に「アプリ情報を取得しています…」と進捗バーを出す。既存の `ls_backend_refresh_cache_async()` で取得し、終わったらカタログを読み直して一覧を出す。失敗したら「アプリ情報を取得できませんでした」をエラー表示して、手元のカタログで続ける。カタログが空のときは、「見つかりませんでした」の代わりに「アプリ情報がありません。ネットワーク接続を確認して、アプリを起動し直してください」と出す |

### 3. README

- インストール手順から「もう一度 `apt update`」と「`--no-install-recommends` を付けない」の注意を削除した
- 代わりに、初回の起動時にアプリ情報を自動で取得することを書いた

### 4. E2E テスト (`e2e/tests/test_catalog_bootstrap.py`、新規)

- カタログ・アイコン・dep11 のリスト・AppStream のキャッシュ・stamp を消して、インストール直後の状態にする
- アプリを起動し、「アプリ情報を取得しています…」が出ることを確かめる。その後に、検索が使えるようになり、galculator のアイコンの取得元が `cached` になることを確かめる
- teardown では、失敗したときに備えて、カタログがなければ `apt-get update` で元に戻す

## 再現方法

1. ビルドと E2E
   ```bash
   ./e2e/dev.sh exec bash -c 'cd /work && ninja -C build'
   ./e2e/dev.sh test
   ```
2. deb をインストールしただけの状態での確認 (E2E コンテナ内)
   ```bash
   packaging/build-deb.sh
   ./e2e/dev.sh exec bash -c '
     sudo apt-get purge -y lxde-software apt-config-icons apt-config-icons-large appstream
     sudo rm -f /var/lib/swcatalog/yaml/* /var/lib/apt/lists/*dep11*
     sudo rm -rf /var/lib/swcatalog/icons/* /var/cache/swcatalog/cache/*
     rm -rf ~/.cache/appstream ~/.cache/lxde-software/catalog-refresh-stamp
     sudo apt-get install -y /work/dist/lxde-software_0.1.0_amd64.deb
     LANG=ja_JP.UTF-8 setsid gio launch /usr/share/applications/io.github.miminashi.LxdeSoftware.desktop &'
   ```

## 結果

- `ninja -C build`: 警告なし
- `./e2e/dev.sh test`: **24 件すべて成功** (新しい bootstrap テストを含む、170 秒)。アプリのログに CRITICAL / WARNING はない
- bootstrap テストでは、取得の開始から一覧が出るまで約 11 秒だった
- deb: lintian (`--pedantic`) の指摘は 0 件。Depends に `appstream` と `apt-config-icons` が入った
- deb をインストールしただけの状態からの確認 (実機と同じ手順):

| 時点 | `/var/lib/swcatalog/yaml` | `/var/lib/swcatalog/icons` |
|---|---|---|
| purge して消した後 | 0 件 | 0 件 |
| `apt install ./…deb` の後 (`apt update` はしていない) | 0 件 | 0 件 |
| メニュー (desktop ファイル) から起動した後 | 1 件 | 1 件 (`debian-trixie-main`) |

- 起動した後、「ゲーム」カテゴリに 430 件がアイコンつきで出た (添付の画面)

## 補足・残っている課題

- 取得に失敗したとき (オフラインなど) に、空のときの表示が新しい文言になることは、実際の画面では確かめていない
- 取得し直すのは 1 日 1 回まで。その間にネットワークが直った場合は、「更新」タブの「更新を確認」で取得できる。ただし、そのあとカタログを読み直すにはアプリの再起動が必要
- 取得中も「探す」などのタブは押せる。ただし、一覧はまだ空のまま
- 実機のユーザーは、今の deb を入れ直すだけで直る (アイコンは、新しい依存の `apt-config-icons` が入り、次の起動時にアプリが取得する)
