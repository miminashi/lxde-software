# lxde-software 初期スコープ実装 + E2E テスト プラン

## Context

前回の調査レポート（`report/2026-12-11_230801_gnome_software_structure_survey.md`）で決めた初期スコープ（カテゴリ表示・検索・詳細、インストール/削除、インストール済み一覧、更新の一覧と適用）を、LXDE 向けの軽量アプリとして実装する。
E2E テスト環境は別セッション b65a9f89（「LXDE開発環境のDocker構築」, `e2e/` 配下: Debian trixie + Xvfb + LXDE + AT-SPI + PackageKit、`e2e/dev.sh`、`e2e/lib/e2e.py`）が構築中なので、その完了を待ってから E2E テストを実施する。
ホストには `appstream` / `packagekit-glib2` の開発ヘッダがないため、ビルドと実行はコンテナ内で行う（Dockerfile に `libgtk-3-dev libappstream-dev libpackagekit-glib2-dev meson` が入っている）。

## 方針

- 言語・ツールキット: C + GTK3 + meson（コンテナの開発パッケージと整合、軽量）
- データ源: libappstream の `AsPool`（システムの DEP-11 カタログ + metainfo）。gnome-software の独自 libxmlb silo は使わない
- パッケージ操作: `packagekit-glib2` の `PkTask`（polkit による権限昇格は PackageKit に任せる）
- 常駐・プラグイン機構・flatpak 等はなし。単一プロセス・単一ウィンドウ
- E2E 向けに各ウィジェットへ accessible name を付ける（AT-SPI から検索・操作できるように）

## ファイル構成（新規）

```
meson.build
app/
  meson.build
  main.c              GtkApplication 起動
  ls-window.[ch]      メインウィンドウ: GtkStackSwitcher で「探す / インストール済み / 更新」の 3 ページ + 検索バー
  ls-catalog.[ch]     AsPool の読み込み (非同期)・検索・カテゴリ別一覧・ID 検索
  ls-backend.[ch]     PkTask ラッパー: resolve (インストール状態), install, remove, get_updates, update の async API と進捗コールバック
  ls-app-row.[ch]     一覧の行 (アイコン・名前・概要・状態)
  ls-details.[ch]     詳細ページ (名前・概要・説明・ライセンス・パッケージ名・インストール/削除ボタン・進捗バー)
data/
  lxde-software.desktop
e2e/tests/test_lxde_software.py   ← E2E テスト追加
```

※ CLAUDE.md で `src/` は外部プロジェクトのソース置き場と定めているため、自作コードは `app/` に置く。

## 実装の要点

- `ls-catalog`: `as_pool_new()` → `as_pool_load_async()`。`as_pool_search()` / `as_pool_get_components_by_categories()` / `as_pool_get_components_by_id()`（AppStream 1.0 の `AsComponentBox` API）。表示対象は `AS_COMPONENT_KIND_DESKTOP_APP` で pkgname を持つもの
- カテゴリ: AudioVideo, Development, Education, Game, Graphics, Network, Office, Science, System, Utility の固定リスト
- `ls-backend`: インストール状態は `pk_client_resolve_async`（`PK_FILTER_ENUM_INSTALLED` / `NEWEST`）で pkgname → package-id。install は `pk_task_install_packages_async`、remove は `pk_task_remove_packages_async`（autoremove なし）、更新一覧は `pk_client_get_updates_async`、適用は `pk_task_update_packages_async`。進捗は `PkProgress` の percentage をコールバックで UI へ
- インストール済み一覧: AsPool の desktop-app のうち pkgname が resolve(installed) で見つかるもの（resolve は一括で投げる）
- 更新ページ: パッケージ単位の一覧 + 「すべて更新」ボタン + 「更新を確認」(`pk_client_refresh_cache_async`)
- エラーは GtkInfoBar に表示

参考: `src/gnome-software/plugins/packagekit/gs-plugin-packagekit.c`, `packagekit-common.c`（resolve → install の流れ）、`lib/gs-appstream.c`（AsComponent からの情報抽出）

## 手順

1. `app/` に上記を実装し、`meson.build` を作成
2. セッション b65a9f89 の完了を待つ: ListAgents で状態が idle になり、`e2e/dev.sh up` と `e2e/dev.sh test`（既存の `test_environment.py`）が通ることを確認。未完了の間は待機（Monitor/ScheduleWakeup で確認）。必要なら SendMessage で完了予定を問い合わせる
3. コンテナ内でビルド: `./e2e/dev.sh exec bash -c 'cd /work && meson setup build-e2e && ninja -C build-e2e'`
4. E2E テスト `e2e/tests/test_lxde_software.py` を追加（`e2e.py` の `get_app`/`find`/`click`/`set_text`/`wait_until`、`conftest.py` の `run_app` フィクスチャを利用）
5. 実行: `./e2e/dev.sh test tests/test_lxde_software.py`。失敗時はスクリーンショット（conftest が自動保存）とログ（`e2e/artifacts/logs/`）で原因を調べて修正
6. レポート作成（CLAUDE.md のルールどおり、プランファイルを添付）
7. ユーザーが触れるよう、コンテナ内で lxde-software を起動したままにし、noVNC の URL を最後に案内する
   - `e2e/compose.yaml` は noVNC を `127.0.0.1:6080` にしか公開していない（VNC は認証なし）。ホストは `10.1.6.1` / `192.168.39.189`
   - 案内: ホスト上なら `http://localhost:6080/vnc.html?autoconnect=1&resize=scale`。別マシンからは SSH ポート転送（`ssh -L 6080:localhost:6080 ubuntu@10.1.6.1`）後に同じ URL
   - 公開範囲を広げる（`0.0.0.0` にバインド）のは認証なしになるため、ユーザーに確認してから行う

## E2E テスト項目

テスト用パッケージは、コンテナ内で `appstreamcli search` を使い、DEP-11 にあり依存が小さい GUI アプリ（候補: galculator）を選ぶ。

1. 起動して 3 ページ（探す / インストール済み / 更新）のタブがある
2. カテゴリ「Utility」をクリックするとアプリ一覧が表示される
3. 検索欄に「galculator」と入力すると結果に表示される
4. 詳細を開くと名前・概要・「インストール」ボタンがある
5. インストール → 完了後、ボタンが「削除」になり `dpkg -s galculator` が成功
6. インストール済みページに表示される
7. 削除 → `dpkg -s` が失敗し、ボタンが「インストール」に戻る
8. 更新ページが表示され、エラーなく「更新を確認」できる（更新の有無は環境依存なので一覧表示の成否のみ確認）

## 検証

- コンテナ内で `ninja -C build-e2e` が警告なしでビルドできる
- `./e2e/dev.sh test` で既存の環境テストと新規テストがすべて PASS
- 主要画面のスクリーンショットを `e2e/artifacts/` から取り、レポートに添付
