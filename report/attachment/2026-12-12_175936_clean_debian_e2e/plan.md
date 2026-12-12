# 素の Debian を再現する E2E 環境 (A) と、アイコン判定・診断の強化 (B)

## Context

Debian の実機に deb を入れると、アプリのアイコンが歯車になる。今の E2E 環境 (`e2e/Dockerfile`) では再現できない。理由は、E2E 環境があらかじめ次のように整えてあるから。
- appstream・apt-config-icons(-large)・packagekit が最初から入っている
- `apt update` を済ませ、アプリ情報 (DEP-11) とアイコンがそろっている
- Recommends を入れていない
- apt のソースが main だけ

ユーザーが実機を触れるようになるまでに、次の 2 つを進める。
- A: 素の Debian からの導入を再現する E2E を作り、原因の候補を確かめる
- B: アプリのアイコン判定と診断出力を強くする

調べて分かったこと (`debian:trixie` での `apt-get install -s task-lxde-desktop`):
- 実機に近い構成 (LXDE デスクトップのタスク) は 1249 パッケージ
- polkitd・lxpolkit・synaptic・lightdm は入る
- **packagekit・appstream・apt-config-icons は入らない**。これらは deb を入れたときに初めて入る

原因の候補:
1. **packagekitd の設定が古いまま**: packagekitd が動いている間に apt-config-icons が入ると、古い apt 設定のまま更新し、アイコンを取得しない。ユーザーは旧版 (Recommends に apt-config-icons があった) から入れ替えているので、最有力
2. apt update が一部で失敗すると、appstream の展開フックが動かない
3. root の umask が厳しく、展開されたアイコンを一般ユーザーが読めない
4. アプリの判定が「icons に何かのディレクトリがあれば OK」と大まかで、さらに 1 日 1 回の制限がかかっている

## A. 素の Debian の E2E (新規 `e2e/clean/`)

### イメージ `e2e/clean/Dockerfile` (`lxde-clean`)
- `debian:trixie` に `task-lxde-desktop` を Recommends つきで入れる (インストーラーで LXDE を選んだ状態)。ビルドは eatmydata を使う
- テストに必要なものだけを足す: xvfb, x11vnc, novnc, websockify, at-spi2-core, python3-pyatspi, python3-pytest, xdotool, wmctrl, imagemagick, locales (ja_JP), fonts-noto-cjk, sudo
- **packagekit・appstream・apt-config-icons は入れない**。入っていないことをビルドの最後で確かめる (入っていたら失敗させる)
- apt のソースを、インストーラーが書く形 (`/etc/apt/sources.list` に main と non-free-firmware、deb-src、security、updates) に置き換え、`apt-get update` する。DEP-11 はまだ取得されない
- ユーザーは `dev` (sudo グループ、NOPASSWD)
- `e2e/start.sh`・`tools/`・`lib/` を使い回す
- 実機と違って残る点
  - logind がないので、lxpolkit は無効にする
  - polkit は `e2e/polkit/50-dev-packagekit.rules` で許可する。実機の `allow_active` の代わり
  - 違いはレポートと `e2e/README.md` に書いておく

### 実行 `e2e/clean/run.sh [シナリオ...]`
- 状態が変わるので、シナリオごとに新しいコンテナを起動する。`/work` にリポジトリ、`dist/` に deb をマウントする
- 中で `pytest e2e/clean/tests/test_<シナリオ>.py` を実行し、終わったらコンテナを消す
- 事前に `packaging/build-deb.sh` で deb を作る (なければ作る)

### シナリオ (`e2e/clean/tests/`、共通処理は `conftest.py`)
- **`test_fresh_install`**: 新規インストール
  1. `sudo apt install -y ./lxde-software_*.deb` を実行する
  2. デスクトップファイルから、日本語ロケールでアプリを起動する
  3. 「アプリ情報を取得しています…」から一覧が表示されることを確かめる
  4. galculator と「ゲーム」カテゴリの先頭のアプリで、アイコンの取得元が `cached` であることを確かめる
- **`test_upgrade_running_packagekitd`**: 候補 1 の再現
  1. packagekit と appstream だけを入れて (旧版の状態)、packagekitd を起動し、`pkcon refresh` を実行する。アプリ情報はあるが、アイコンはない状態になる
  2. packagekitd が動いたまま deb を入れる (apt-config-icons が入る)
  3. アプリを起動し、アイコンが `cached` で出ることを確かめる
- 候補 2・3 は、まずコンテナで手作業で試す
  - 2: 届かないリポジトリを足して apt update を失敗させる
  - 3: `sudo sh -c 'umask 077; apt-get update'`
  - 再現したら、テストに加える
- **再現したら、その場で直す**
  - 候補 1 が当たっていた場合: キャッシュの更新の前に、PackageKit に終了を依頼する (`pk_control_suggest_daemon_quit`)。次の呼び出しで、新しい設定を読んだ packagekitd が起動する
  - 直した後で、同じシナリオが通ることを確かめる

## B. アプリのアイコン判定と診断

### アイコンのファイル探索を共通化
- `app/ls-app-row.c` の `find_cached_icon` と `icon_roots` を、`app/ls-swcatalog.[ch]` の `ls_swcatalog_find_cached_icon()` に移す
- 存在だけでなく、読めるか (`g_access R_OK`) も確かめる。読めない場合は理由 (EACCES など) を返す

### 判定を「症状」で行う
- `app/ls-catalog.[ch]` に `ls_catalog_count_icons (self, &with_cached, &missing)` を追加する
  - 対象は、cached アイコンを持つデスクトップアプリ
  - そのうち、ファイルが見つからないもの・読めないものを数える
- `ls_swcatalog_needs_refresh()` を変える
  - これまでの「icons にディレクトリがあるか」の代わりに、「cached アイコンを持つアプリの半分以上でファイルがない」を条件にする
  - 取得元ごとの欠け、空のディレクトリ、権限の問題も拾える
  - 呼び出しは `ls-window.c` の `startup_step_done` から、カタログを渡して行う
- 取得が成功して読み直した後も欠けが多い場合
  - 警告をログに出す
  - `show_error` で「アイコンを取得できませんでした」を出す
  - 1 日 1 回の制限は残す (オフラインのときに、起動のたびに待たせないため)

### 診断出力 `LS_DEBUG=1`
- `main.c`: `LS_DEBUG` が設定されていれば、`G_MESSAGES_DEBUG=lxde-software` を設定する
- `app/meson.build`: `-DG_LOG_DOMAIN="lxde-software"` を追加する
- 起動時に `g_debug` で出すもの
  - カタログのディレクトリの中身
  - `/var/lib/swcatalog/icons/<origin>/<size>` ごとの件数
  - アプリ数、cached アイコンを持つ数、欠けている数
  - 欠けているアイコンの例 (最大 5 件。探したパスと理由)
  - `apt-config dump` の DEP-11 の IndexTargets (`DefaultEnabled` の値)。apt の設定でアイコンが有効になっているか
  - キャッシュの更新の結果
- アイコンを表示するたびに出すもの: 取得元 (cached / stock / theme / generic) と、なぜその取得元になったか
- `data/lxde-software.1` と README の「うまく動かないとき」に、`LS_DEBUG=1 lxde-software` を書く

### 既存のテスト
- `e2e/tests/test_catalog_bootstrap.py` などは、今の判定の条件 (icons が空) のまま通るはず。全件 PASS を確認する

## 記録
- レポート `report/<ts>_clean_debian_e2e.md`
  - 実機との違い
  - 各シナリオの結果
  - 候補 1〜3 の検証結果
  - プランを添付する
- 作業の区切りごとにコミットする。push はユーザーの指示を待つ

## 検証
1. `ninja -C build` が警告なしで通る
2. `./e2e/dev.sh test` が全件 PASS (既存の 24 件)
3. `e2e/clean/run.sh` で両方のシナリオが PASS
   - 候補 1 が再現した場合: 直す前に FAIL し、直した後に PASS することを記録する
4. `LS_DEBUG=1` で起動すると、上の診断が出る
5. icons を消した状態、`chmod 700` にした状態で起動して、取得処理が走る (判定が効く) ことを確かめる
