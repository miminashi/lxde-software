# LXDE E2E テスト環境

デスクトップのないサーバ上で、Debian trixie + LXDE のコンテナを Xvfb で動かし、
コーディングエージェントが GUI アプリを起動・観察・操作・デバッグできるようにする環境。
人間は noVNC でブラウザから画面を観察できる。

```
[ホスト: エージェント]  ./e2e/dev.sh exec ... / docker exec lxde-dev ...
        │                         ▲ スクショ・ログは e2e/artifacts/ に出力 (ホストから直接読める)
        ▼
┌──────── lxde-dev (debian:trixie, user=dev UID=ホストと同じ) ────────┐
│ system bus ── polkitd / packagekitd / AppStream カタログ            │
│ Xvfb :1 (1280x800) ── LXDE (lxsession + openbox + lxpanel + pcmanfm)│
│ session bus: unix:path=/run/user/1000/bus (固定。exec 側も ENV で共有)│
│ AT-SPI (pyatspi) / xdotool / wmctrl / import / gdb / strace         │
│ x11vnc (localhost:5900) → websockify + noVNC (:6080)                │
└────────────────────────────────────────────────────────────────────┘
/work = プロジェクトルート (bind mount)
```

## 起動・停止

```sh
./e2e/dev.sh up        # ビルド + 起動 + デスクトップ起動待ち
./e2e/dev.sh test      # 受け入れテスト (pytest) 実行
./e2e/dev.sh shell     # コンテナ内シェル
./e2e/dev.sh down      # 停止・削除 (コンテナ内でインストールしたパッケージ等は消える)
./e2e/dev.sh rebuild   # ベースを更新して再ビルド + 作り直し (キャッシュあり。全部やり直すなら --no-cache)
```

### イメージにパッケージを足すとき

`Dockerfile` のパッケージは変更の少ない順にレイヤーを分けてある。新しいパッケージは末尾の
「4. 追加パッケージ」レイヤーに書く (再ビルドは数十秒)。上のレイヤーを変えると以降を全部やり直す
(フルビルドは HDD 上で約 4 分)。追加分が溜まったら、まとめて上のレイヤーへ統合する。

観察: `http://<ホストのアドレス>:6080/vnc.html?autoconnect=1&resize=scale`
(既定でホストの全アドレス `0.0.0.0:6080` に公開。localhost のみに絞る場合は `NOVNC_BIND=127.0.0.1 ./e2e/dev.sh up` とし、リモートからは `ssh -L 6080:localhost:6080 <server>` で見る)

## エージェント向けツール (コンテナ内 PATH 上)

| コマンド | 説明 |
|---|---|
| `screenshot.sh [path]` / `screenshot.sh -w <窓名>` | PNG 保存しパスを出力。既定 `/work/e2e/artifacts/shots/` |
| `click.sh x y [button] [--double]` | 座標クリック |
| `type.sh "text"` / `type.sh --key ctrl+a Return` | 文字入力 / キー送信 |
| `a11y_tree.py` | AT-SPI 対応アプリ一覧 |
| `a11y_tree.py <app> [--all] [--depth N]` | ウィジェットツリー (role / name / 座標 / center / states) |
| `a11y_tree.py <app> --find button "OK"` | 条件に一致するノードのみ |
| `run_app.sh [--gdb\|--strace] [--geometry X,Y,W,H] [--name N] <bin> [args]` | バックグラウンド起動 → ウィンドウを 0,0/1024x700 に固定。ログは `artifacts/logs/<name>.log` (`-gdb.log`, `-strace.log`) |
| `stop_app.sh <name>` | run_app.sh で起動したアプリを停止 |
| `wait_window.sh <regex> [sec]` | ウィンドウ出現待ち |
| `desktop_ready.sh [sec]` | デスクトップ起動完了待ち |

ホストからの例:

```sh
./e2e/dev.sh exec run_app.sh --gdb /work/build/lxde-software
./e2e/dev.sh exec a11y_tree.py lxde-software
./e2e/dev.sh exec click.sh 512 300
./e2e/dev.sh shot                 # → ホスト側の PNG パスが出る。そのまま Read で画像として見られる
cat e2e/artifacts/logs/lxde-software-gdb.log
```

## E2E テストの書き方

`e2e/tests/` に pytest で書く。`e2e/lib/e2e.py` (コンテナ内では `import e2e`) が AT-SPI 操作をまとめている。

```python
import e2e

def test_search(run_app):
    run_app("/work/build/lxde-software", name="app")
    app = e2e.get_app("lxde-software")
    e2e.set_text(e2e.find(app, role="text", name="Search"), "terminal")
    e2e.key("Return")
    assert e2e.wait_until(lambda: e2e.find_all(app, role="list item", name_re="LXTerminal"), 15)
```

- `find(root, role=, name=, name_re=, showing=, timeout=)` は見つかるまで待つ (なければ `NotFound`)
- role は `a11y_tree.py` の表示どおり (trixie の at-spi ではボタンは `button`。旧名 `push button` も可)
- `click(acc)` は AT-SPI のアクションを優先し、なければ中心座標を xdotool でクリック
- `set_text(acc, text)` は EditableText で直接入力 (日本語も確実)。`type_text` は xdotool 経由
- 失敗したテストは自動でスクリーンショットを `artifacts/shots/FAIL-*.png` に保存
- アプリ側はウィジェットに accessible name を付けておくとテストが安定する
  (GTK3: `atk_object_set_name(gtk_widget_get_accessible(w), "...")`)

## PackageKit / AppStream

- system bus を起動しており、polkitd・packagekitd は D-Bus activation で起動する (systemd 不要)
- `polkit/50-dev-packagekit.rules` で `dev` ユーザーに PackageKit 操作を無認証で許可している
  (認証ダイアログの挙動を試す場合はこのルールを外す)
- AppStream カタログ (DEP-11) はイメージビルド時の `apt-get update` で取得済み
- インストール操作はコンテナ内にのみ反映される。`./e2e/dev.sh down && ./e2e/dev.sh up` でクリーンな状態に戻る

## 素の Debian からの E2E (`e2e/clean/`)

開発用の環境 (上記) は、appstream・apt-config-icons・packagekit を入れ、アプリ情報も取得済みの状態から始まる。
インストール直後の問題を確かめるため、別のイメージ `lxde-clean` で「インストーラーで LXDE を選んだだけの Debian」
に deb を入れるところから試す。

```bash
./e2e/clean/run.sh                    # すべてのシナリオ (e2e/clean/tests/test_*.py)
./e2e/clean/run.sh fresh_install      # シナリオを指定
KEEP=1 ./e2e/clean/run.sh fresh_install   # 終わってもコンテナ (lxde-clean-<シナリオ>) を残す
REBUILD=1 ./e2e/clean/run.sh          # イメージを作り直す
```

- シナリオごとに新しいコンテナを作る (システムの状態を変えるため)。deb は `dist/` の最新を使う。アプリの変更を試すときは先に `packaging/build-deb.sh` で作り直す
- イメージ: `task-lxde-desktop` を Recommends つきで入れ、apt のソースはインストーラーが書く形 (main non-free-firmware、deb-src、security、updates)。packagekit・appstream・apt-config-icons は入っていない
- アプリは `LS_DEBUG=1` で起動する。ログは `artifacts/clean/logs/lxde-software.log`、スクリーンショットは `artifacts/clean/shots/`
- 実機と違う点: systemd・logind がない (lxpolkit は無効、PackageKit は `polkit/50-dev-packagekit.rules` で許可)。lightdm は動かさず、start.sh で LXDE を直接起動する

## 注意

- **x11vnc は認証なし**で、noVNC は既定で `0.0.0.0:6080` に公開している。同じネットワークに届く人なら誰でもデスクトップを操作でき、コンテナ内では sudo も使える (`/work` 経由でプロジェクトのファイルも書き換えられる)。信頼できないネットワークにつながる場合は `NOVNC_BIND=127.0.0.1` にすること
- PATH は実機の一般ユーザーに合わせて `/usr/local/games:/usr/games` を含めている。ないと、GIO が `/usr/games` のゲームの desktop ファイルを無効とみなし、メニューから起動できない (`Invalid desktop entry file`)
- Qt アプリを試す場合は `QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1` を付ける
- systemd / logind / udev 依存の挙動を確認する必要が出たら VM (KVM) への移行を検討する
