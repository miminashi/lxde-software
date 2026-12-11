# LXDE E2E テスト環境 (Docker + Xvfb + AT-SPI) 構築レポート

- **実施日時**: 2026年12月11日 23:41 (JST)

## 添付ファイル

- [テストアプリ表示時のスクリーンショット (アイコンテーマ追加前)](attachment/2026-12-11_234142_e2e_environment_setup/testapp.png)
- [lxpolkit のエラーダイアログ (修正前)](attachment/2026-12-11_234142_e2e_environment_setup/lxpolkit-error.png)
- [最終状態のデスクトップ](attachment/2026-12-11_234142_e2e_environment_setup/desktop-final.png)

## 前提・目的

- 背景: デスクトップ環境のないサーバ上で、LXDE 向け軽量ソフトウェアセンター (gnome-software 代替) を開発する。コーディングエージェントが GUI を起動・観察・操作・デバッグでき、E2E テストまで自動実行できる環境が必要
- 目的: 別途まとめられた構成案 (Docker + Xvfb + LXDE + xdotool + AT-SPI + noVNC) をもとに環境を構築し、受け入れ条件を自動テストで確認する
- 前提条件:
  - Docker が使えること (ホストの `ubuntu` ユーザーは docker グループに所属)
  - 開発対象アプリは GTK3 + AppStream + PackageKit 構成 ([前回レポート](2026-12-11_230801_gnome_software_structure_survey.md) の方針)
  - systemd / logind / udev 依存の挙動は対象外 (必要になれば VM へ移行)

## 環境情報

- ホスト: Ubuntu 24.04.3 LTS (x86_64, kernel 6.8.0-147-generic, QEMU 仮想 CPU 32 コア, RAM 31GiB, ストレージ 2.0TB LVM, 空き 406GB)
- Docker: 28.5.2 / Docker Compose v2.40.3
- コンテナ: `debian:trixie` (13.3), イメージ `lxde-dev` 1.78GB
- 主なパッケージ (コンテナ内)

| パッケージ | バージョン |
|---|---|
| lxsession / lxpanel / openbox | 0.5.6-2 / 0.11.1-1 / 3.6.1-12+b2 |
| libgtk-3-0t64 | 3.24.49-3 |
| at-spi2-core / python3-pyatspi | 2.56.2-1+deb13u2 / 2.46.1-1 |
| packagekit / polkitd / appstream | 1.3.1-1+deb13u1 / 126-2 / 1.0.5-1 |
| x11vnc / novnc / gdb | 0.9.17-1 / 1.6.0-2 / 16.3-1 |

## 構成案からの変更点

| # | 変更 | 理由 |
|---|---|---|
| 1 | 環境一式を `src/` ではなく `e2e/` に配置。プロジェクトルートを `/work` にマウント | CLAUDE.md で `src/` は外部ソースの置き場と決まっているため |
| 2 | `dbus-launch` をやめ、セッションバスを固定パス `unix:path=/run/user/1000/bus` で起動して `ENV` で配布 | `dbus-launch` のランダムなアドレスは、後から `docker exec` するツール (a11y_tree.py 等) から見えず、AT-SPI に接続できない |
| 3 | system bus を起動し、polkitd / packagekitd を D-Bus activation で動かす (systemd なし)。AppStream カタログ (DEP-11) をビルド時に取得 | 開発対象のバックエンドが PackageKit + AppStream のため、インストール操作まで E2E で確認したい |
| 4 | 非 root ユーザー `dev` (UID/GID はホストに合わせる) で実行し、polkit ルールで `dev` に PackageKit 操作を許可 | `/work` に作るファイルの所有者をホストと揃え、権限の経路を本番に近づけるため |
| 5 | スクリーンショットとログを `/work/e2e/artifacts/` (ホスト側 `e2e/artifacts/`) に出力 | `docker cp` が不要になり、エージェントがホスト側でそのまま画像を読める |
| 6 | pytest と AT-SPI ヘルパー (`e2e/lib/e2e.py`)、テスト用 GTK3 アプリを追加 | 受け入れ条件をテストとして自動化し、本体アプリの E2E テストの土台にする |
| 7 | `init: true`、`cap_add: SYS_PTRACE`、x11vnc を `-localhost` で起動 | ゾンビプロセスの回収、gdb/strace の利用、VNC を外に出さないため |
| 8 | ツール・ライブラリはマウントされた `/work/e2e/{tools,lib}` を優先 (`/opt/e2e` はビルド時のコピー) | ツールを編集するたびに再ビルドしなくて済むように |
| 9 | lxpolkit を `/bin/true` に置き換え、light-locker を自動起動から外し、スクリーンセーバー / DPMS を無効化 | logind がないため lxpolkit が「No session for pid」ダイアログを画面中央に出し、テストの邪魔になる。Xvfb は既定で 10 分後に画面を消す |
| 10 | アイコンテーマ (lxde-icon-theme, adwaita-icon-theme) と日本語フォント (fonts-noto-cjk) を追加 | パネルやアプリのアイコンが代替画像になる。日本語 UI を表示するため |

## 作成したファイル

```
e2e/
├── Dockerfile / compose.yaml / .dockerignore / .gitignore / pytest.ini
├── start.sh                 # system bus → Xvfb → session bus → LXDE → x11vnc → noVNC (各段階は待ち合わせで確認)
├── dev.sh                   # ホスト側ラッパー: up / down / rebuild / shell / exec / shot / test / logs
├── polkit/50-dev-packagekit.rules
├── tools/                   # コンテナ内 PATH
│   ├── screenshot.sh  click.sh  type.sh  a11y_tree.py
│   ├── run_app.sh (--gdb / --strace / --geometry)  stop_app.sh
│   └── wait_window.sh  desktop_ready.sh
├── lib/e2e.py               # AT-SPI ヘルパー (get_app / find / click / set_text / dump / screenshot ...)
├── testapps/                # 動作確認用 GTK3 アプリ (クラッシュボタン付き)
├── tests/                   # pytest (conftest.py, test_environment.py)
├── artifacts/               # スクリーンショット・ログ (git 管理外)
└── README.md                # 使い方
```

## 再現方法

1. イメージをビルドし、コンテナを起動する (デスクトップの起動完了まで待つ)
   ```bash
   cd /home/ubuntu/projects/lxde-software
   ./e2e/dev.sh up
   ```
2. 受け入れテストを実行する
   ```bash
   ./e2e/dev.sh test tests/test_environment.py
   ```
3. ブラウザで観察する (リモートからは `ssh -L 6080:localhost:6080 <server>`)
   ```
   http://localhost:6080/vnc.html?autoconnect=1&resize=scale
   ```
4. 手動で操作する例
   ```bash
   ./e2e/dev.sh exec run_app.sh --gdb /work/e2e/testapps/build/e2e-testapp
   ./e2e/dev.sh exec a11y_tree.py e2e-testapp
   ./e2e/dev.sh exec click.sh 514 94
   ./e2e/dev.sh shot
   ```

## 結果

受け入れ条件と、追加で確認した項目は、すべて pytest で成功した (`8 passed in 25.61s`)。

| # | 受け入れ条件 | テスト | 結果 |
|---|---|---|---|
| 1 | LXDE デスクトップ (パネル付き) が表示される | `test_lxde_panel_running` | PASS |
| 2 | `screenshot.sh` で画面を取得できる | `test_screenshot` | PASS |
| 3 | lxterminal に `click.sh` / `type.sh` で入力できる | `test_lxterminal_typing` (入力したコマンドが実行され、ファイルが作られることを確認) | PASS |
| 4 | `a11y_tree.py` でウィジェットツリーを取得できる | `test_a11y_tree_and_interaction` (ツリー取得、日本語入力、AT-SPI のアクションと座標クリックの両方でボタン押下) | PASS |
| 5 | `run_app.sh --gdb` でクラッシュ時のバックトレースが残る | `test_gdb_backtrace` (`SIGSEGV`、`do_crash` のフレームを確認) | PASS |
| 追加 | PackageKit でパッケージを解決できる | `test_packagekit_resolve` | PASS |
| 追加 | AppStream カタログで検索できる | `test_appstream_catalog` | PASS |
| 追加 | dev ユーザーが polkit 経由でパスワードなしにインストール・削除できる | `test_packagekit_install_via_polkit` (`sl`) | PASS |

gdb ログの抜粋:

```
===== BACKTRACE =====
#0  0x00005db29263c35c in do_crash (reason=0x5db29263d041 "--crash option") at e2e-testapp.c:14
        p = 0x0
#1  0x00005db29263c445 in crash_idle (d=0x0) at e2e-testapp.c:27
```

`a11y_tree.py` の出力例:

```
[application] 'e2e-testapp'
  [frame] 'E2E Test App' @(0,0 1028x725) center=(514,362)
    [filler] '' @(14,35 1000x676) center=(514,373)
      [text] 'Name' @(14,35 1000x34) center=(514,52) {editable}
      [button] 'Say hello' @(14,77 1000x34) center=(514,94)
```

## 構築中に見つけた問題と対処

- **AT-SPI の状態名を取得できない**: trixie の pyatspi では `str(StateType)` が `<enum ATSPI_STATE_SHOWING ...>` という形式になり、状態の判定に失敗していた (ほぼすべてのノードが insensitive と判定されていた)。`value_nick` を使うように修正した
- **role 名の変更**: at-spi 2.56 では、ボタンの role 名が `push button` ではなく `button` になっている。`find()` は旧名でも一致するように別名表を持たせた
- **lxpolkit のエラーダイアログ**: logind のセッションがないため「No session for pid 128」が表示される。lxpolkit は lxsession が組み込み設定で起動するため、autostart の無効化では止まらない。lxpolkit を `/bin/true` に置き換えて対処した (認可は polkit ルールで行う)
- **スクリーンセーバー**: Xvfb は既定で timeout 600 秒。lxsession の起動後に `xset s off -dpms` を実行して無効化した

## 本体アプリのテストについて (参考)

並行して本体を実装しているセッションが `e2e/tests/test_app_lxde_software.py` を追加していた。環境を修正した後の結果は、成功 3 件、失敗 5 件だった。失敗の原因はアプリ側と判断した。検索結果の list item の名前が AppStream の表示名 (`Galculator`) ではなく、パッケージ名 (`galculator`) になっている。この点は本体のセッションに伝えた。

## 追記: noVNC の公開範囲の変更

- ユーザーの判断で、noVNC を `127.0.0.1:6080` から `0.0.0.0:6080` (認証なし) の公開に変更した (`compose.yaml` は `"${NOVNC_BIND:-0.0.0.0}:6080:6080"`)
- 同じネットワークに届く人なら誰でもデスクトップを操作できる (コンテナ内で sudo も使え、`/work` も書き換えられる)。localhost のみに戻す場合は `NOVNC_BIND=127.0.0.1 ./e2e/dev.sh up`
- 確認: ホストから `curl http://10.1.6.1:6080/vnc.html` と `curl http://192.168.39.189:6080/vnc.html` を実行し、どちらも HTTP 200

## 今後の課題

- 操作ツールを MCP サーバ化し、`docker exec` を経由せずにエージェントから直接呼べるようにする
- 認証ダイアログ (polkit エージェント) の挙動を確認したくなった場合は、logind 相当が必要になるため VM への移行を検討する
- `xdotool type` は日本語入力が不安定。テストでは `set_text()` (AT-SPI の EditableText) を使う

## 参照した過去のレポート

- [gnome-software ソースコード構成調査レポート](2026-12-11_230801_gnome_software_structure_survey.md)
