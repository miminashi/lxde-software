# lxde-software 初期スコープ実装・E2E テストレポート

- **実施日時**: 2026年12月11日 23:44 (JST)

## 添付ファイル

- [実装プラン](attachment/2026-12-11_234408_lxde_software_initial_scope/plan.md)
- スクリーンショット: [カテゴリ](attachment/2026-12-11_234408_lxde_software_initial_scope/category.png) / [検索](attachment/2026-12-11_234408_lxde_software_initial_scope/search.png) / [詳細](attachment/2026-12-11_234408_lxde_software_initial_scope/details.png) / [インストール後の詳細](attachment/2026-12-11_234408_lxde_software_initial_scope/installed-details.png) / [インストール済み](attachment/2026-12-11_234408_lxde_software_initial_scope/installed-page.png) / [更新](attachment/2026-12-11_234408_lxde_software_initial_scope/updates.png)

## 前提・目的

- 背景: LXDE で使える軽量な gnome-software の代替を作る。前回の調査で、データ源を AppStream と PackageKit に絞り、GTK3 で作る方針を決めた
- 目的: 初期スコープ (カテゴリ表示・検索・詳細、インストール/削除、インストール済み一覧、更新の一覧と適用) を実装し、LXDE デスクトップ上の E2E テストで動作を確かめる
- 前提条件:
  - E2E 環境 (`e2e/`、Docker コンテナ `lxde-dev`) は別セッションが構築したものを使う
  - ホストには AppStream / PackageKit の開発ヘッダがないため、ビルドと実行はコンテナ内で行う

## 参照した過去のレポート

- [gnome-software ソースコード構成調査レポート](2026-12-11_230801_gnome_software_structure_survey.md)
- [E2E 環境構築レポート](2026-12-11_234142_e2e_environment_setup.md)

## 環境情報

- ホスト: Ubuntu 24.04.3 LTS (x86_64)、Docker
- E2E コンテナ `lxde-dev`: Debian 13.3 (trixie)、Xvfb 1280x800 + LXDE (openbox, lxpanel)、AT-SPI、PackageKit + polkit (dev ユーザーはパスワードなしで操作可能)、noVNC
- ライブラリ (コンテナ内): GTK 3.24.49、AppStream 1.0.5、packagekit-glib2 1.3.1
- AppStream カタログ: `/var/lib/swcatalog/yaml` (DEP-11)、2,515 コンポーネント。アイコンのキャッシュはない

## 実装内容

C + GTK3 + meson、合計約 2,100 行。単一プロセス・単一ウィンドウで、常駐もプラグイン機構も持たない。

| ファイル | 役割 |
|---|---|
| `meson.build`, `app/meson.build` | ビルド定義 (gtk+-3.0, appstream ≥ 1.0, packagekit-glib2) |
| `app/main.c` | GtkApplication の起動 |
| `app/ls-catalog.[ch]` | `AsPool` の非同期読み込み、検索 (`as_pool_search`)、カテゴリ別 (`as_pool_get_components_by_categories`)、全アプリ。パッケージ名を持つデスクトップアプリだけを ID で重複除去し、名前順に並べる |
| `app/ls-backend.[ch]` | `PkTask` のラッパー。インストール済み一覧 (`get_packages` INSTALLED)、resolve → install / remove、`refresh_cache`、`get_updates`、`update_packages`。進捗とステータスを日本語で通知する |
| `app/ls-app-row.[ch]` | 一覧の行とアイコン (stock / local / cached、見つからなければテーマから探す) |
| `app/ls-details.[ch]` | 詳細ページ (名前・概要・説明・ライセンス・パッケージ・ウェブサイト、インストール/削除ボタン、進捗バー) |
| `app/ls-window.[ch]` | メインウィンドウ。「探す / インストール済み / 更新」の 3 タブ、検索欄、戻るボタン、エラー表示 (InfoBar) |
| `data/lxde-software.desktop` | デスクトップエントリ |
| `e2e/tests/test_app_lxde_software.py` | E2E テスト (8 件) |

設計上の要点:

- 起動時に、カタログ読み込みとインストール済み一覧の取得を並行して行い、両方が終わると検索欄を有効にする
- 同時に実行する操作 (インストール・削除・更新確認・更新) は 1 つに限り、実行中は他の操作ボタンを無効にする
- E2E と支援技術のため、主要なウィジェットに accessible name を付けた (検索、アプリ一覧、各行のアプリ名、進捗、エラーなど)
- 自作コードは `app/` に置いた (`src/` は CLAUDE.md で外部ソースの置き場と決めているため)

## 再現方法

1. E2E コンテナを起動 (起動済みなら不要)
   ```bash
   ./e2e/dev.sh up
   ```
2. コンテナ内でビルド
   ```bash
   ./e2e/dev.sh exec bash -c 'cd /work && meson setup build && ninja -C build'
   ```
3. E2E テストを実行 (テスト側でもビルドする)
   ```bash
   ./e2e/dev.sh test tests/test_app_lxde_software.py   # アプリのテストのみ
   ./e2e/dev.sh test                                    # 環境テストを含む全件
   ```
4. 手動で起動して操作する
   ```bash
   ./e2e/dev.sh exec run_app.sh /work/build/app/lxde-software
   # ブラウザで http://localhost:6080/vnc.html?autoconnect=1&resize=scale
   ```

## E2E テスト結果

`./e2e/dev.sh test` で **16 件すべて成功** (環境テスト 8 件 + アプリのテスト 8 件、63.9 秒)。

| テスト | 内容 | 結果 |
|---|---|---|
| test_tabs | 「探す / インストール済み / 更新」のタブがある | PASS |
| test_category_list | 「ユーティリティ」でアプリ一覧が出て、戻るでカテゴリに戻れる | PASS |
| test_search | `galculator` の検索結果に表示される | PASS |
| test_details | 詳細ページに名前・「インストール」ボタン・パッケージ名がある | PASS |
| test_install | インストール後にボタンが「削除」になり、`dpkg` 上もインストール済みになる | PASS |
| test_installed_page | インストール済み一覧に表示される | PASS |
| test_remove | 削除後にボタンが「インストール」に戻り、`dpkg` から消え、一覧からも消える | PASS |
| test_updates_page | 更新一覧の取得と「更新を確認」がエラーなく終わる | PASS |

- アプリのログ (`e2e/artifacts/logs/lxde-software.log`) に GTK の CRITICAL / WARNING は出ていない
- 更新ページでは 11 件の更新 (apt, bash, tzdata など) が一覧表示され、「すべて更新」ボタンが有効になった ([スクリーンショット](attachment/2026-12-11_234408_lxde_software_initial_scope/updates.png))。ただし「すべて更新」はコンテナのシステムパッケージを書き換えるため、E2E では押していない

### 途中で見つかった問題と対応

| 問題 | 原因 | 対応 |
|---|---|---|
| 初回実行で「カタログの読み込みが終わらない」で失敗 | E2E ヘルパー `states()` の不具合で、ほぼすべてのノードが insensitive と判定されていた | E2E 環境側のセッションで修正 |
| 検索結果に `Galculator` が見つからない | Debian の DEP-11 では表示名そのものが小文字の `galculator` (`appstreamcli get galculator.desktop` で確認)。アプリは正しく、テストの前提が誤っていた | テストの既定値を `galculator` に変更 |
| アイコンがすべて汎用アイコンになる | コンテナにアイコンのキャッシュ (`/var/lib/swcatalog/icons`) がない | キャッシュの置き場所に `/var/lib/swcatalog/icons` を加え、見つからないときはアイコンテーマから同じ名前を探すようにした |

## 残っている課題

- アイコン: DEP-11 のアイコンキャッシュがない環境では、未インストールのアプリは汎用アイコンになる。また、インストールした直後のアプリのアイコンも、画面を開き直すまで反映されない
- 「すべて更新」による適用はまだ確かめていない (使い捨てのコンテナで、手動またはテストで確かめる必要がある)
- カテゴリのアプリ一覧は全件を一度に描画している。件数が多いカテゴリでの描画時間はまだ測っていない
- 画面は日本語の固定文字列で、翻訳 (gettext) には未対応
- スクリーンショット・評価・レビュー表示は初期スコープの外
