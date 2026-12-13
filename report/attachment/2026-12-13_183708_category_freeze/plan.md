# カテゴリをクリックしたときに固まる問題を直す

## Context

検索の固まりは v0.1.1 で直したが、「探す」でカテゴリのボタンを押したときはまだ固まる (v0.1.1 のレポートで残りの課題として書いたもの)。

原因 (`app/ls-window.c` の `show_category`):
- `ls_catalog_by_category` (`as_pool_get_components_by_categories` と名前順の並べ替え) をメインループで行う
- `fill_app_list` が、カテゴリの全アプリ (数百件) の行を一度に作る。行 1 つに数 ms かかる (アイコンの読み込みなど)。前の行を消す `clear_list` も一度に行う
- カテゴリ表示中にインストール・削除すると、`refresh_lists` が同じ処理をやり直すので、そこでも固まる
- 「インストール済み」ページ (`refresh_installed_page`) も、起動時とインストール・削除のたびに全件を一度に作っている (同じ形の問題なので、一緒に直す)

## 方針

検索で入れた仕組み (スレッドで取得 → 行を idle で 5 件ずつ足す → 古い行は隠して idle で消す → 50 件まで出して残りは「さらに表示」) を、カテゴリにも使う。

### 1. カテゴリの取得をスレッドで行う (`app/ls-catalog.[ch]`)
- `ls_catalog_by_category_async` / `_finish` を足す。`search_thread` と同じ形 (プールを ref して task data に持たせる)。名前順の並べ替えもスレッドで行う
- 共通部分 (プールの ref、GTask の作成) は小さな関数にまとめて、検索と共有する
- 実装の前に、`LS_DEBUG=1` で取得と行の作成の時間を計る (どちらがどれだけ効いているかをレポートに残す)

### 2. 一覧の行を作る仕組みを検索専用から一般化する (`app/ls-window.c`)
- いまの `search_results` / `search_shown` / `search_rows` / `search_fill_id` を、一覧の種類によらない `list_apps` / `list_shown` / `list_rows` / `list_fill_id` に改名する (中身の処理 `extend_search_rows` / `fill_search_rows` / `search_fill_cb` も `extend_list_rows` などに改名し、そのまま使う)
- カテゴリも 50 件まで行にして、残りは「さらに表示 (残り N 件)」の行で 4 倍ずつ増やす (検索と同じ動き)。タイトルは「<カテゴリ名> (N 件)」にして全件数を出す
- `show_category`: 前の取得を取り消して、非同期で取得する。結果が返ったときに、まだ同じカテゴリを開こうとしている (ほかのカテゴリや検索に移っていない) ときだけ表示する。取り消しには検索と同じ `GCancellable` を使い、「最後に始めた取得だけが有効」にする
  - 押してすぐはタイトルだけ変えて一覧ページに移し、行は届いてから足す (押した手応えを先に返す)
- `refresh_lists` のカテゴリ分: 取得し直さず、手元の `list_apps` から行を作り直す (検索と同じ。インストール状態の表示を直すだけなので)
- 「インストール済み」ページ: 同じ仕組みで行を idle で少しずつ足す。ただし件数で切らず全件を出す (インストール済みは一覧として全部見たいため)。このため、行を足す処理の状態 (list・apps・目標件数・idle ID) を 1 つの構造体にまとめて、「探す」の一覧と「インストール済み」の一覧で 1 つずつ持つ
- `fill_app_list` (一度に全件作る関数) は使う所がなくなるので消す

### 3. E2E テスト (`e2e/tests/test_app_lxde_software.py`)
- `test_category_responsive`: 件数の多いカテゴリ (ゲーム・ユーティリティなど、E2E のカタログで一番多いもの) を押してから 2 秒の間、AT-SPI で検索欄を読み続け、読み取りが 0.5 秒を超えない (固まっていない) こと。`typing_latencies` の読み取り部分を関数にして使い回す
- `test_category_more_rows`: 50 件を超えるカテゴリで、行が 50 + 「さらに表示」で、押すと増えること。タイトルに件数が出ること
- 既存の `test_category_list` はそのまま通ること (行が届くのを待つ形になっている)
- 「インストール済み」のテスト (`test_installed_page` など) が、非同期の行の追加でも通ること

### 4. レポート
- `report/<timestamp>_category_freeze.md`: 原因 (計測値)、修正、修正前後の計測、E2E の結果。plan.md を添付する

### 5. リリース v0.1.2 (ユーザーの指示: うまくいったらリリースまで)
- バージョンを 3 か所上げる: `meson.build`、`debian/changelog` (変更点を箇条書き)、metainfo の `<releases>`。README の `wget` の例を v0.1.2 に直す
- `packaging/check-version.sh` を通す
- コミットして main を push → CI が通ったら `v0.1.2` タグを push → Release (deb と SHA256SUMS) を確かめる
- Release の deb を実機に入れて (sha256 を確かめる)、件数の多いカテゴリを押しても固まらないことを確かめる (`LS_DEBUG` のログとスクリーンショット)。レポートに Release の URL と実機の結果を書き足す

## 検証

1. 修正前に、E2E 環境でカテゴリ (件数の多いもの) を押したときの AT-SPI の応答時間と `LS_DEBUG` の時間を計っておく
2. 修正後に同じものを計り、0.5 秒を超えて止まらないことを確かめる。noVNC でカテゴリを押して、すぐページが移ることを目で確かめる (スクリーンショット)
3. `./e2e/dev.sh test` 全件 PASS、`packaging/build-deb.sh` (lintian を含む) と `./e2e/clean/run.sh` 全シナリオ PASS
4. CI 成功、Release v0.1.2 の公開、実機で固まらないこと
