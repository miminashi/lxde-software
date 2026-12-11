# E2E コンテナビルド高速化 — 計測と採用

## Context

`e2e/Dockerfile` のフルビルドは毎回 17〜18 分かかる（buildx 履歴では 3 回とも約 1035 秒）。ほぼすべてが最初の巨大な `apt-get install` レイヤー（582 パッケージ）で、ダウンロードは 9 秒だけ、残りは HDD 上での dpkg の展開と設定（I/O 待ち）である。パッケージを 1 つ足すだけで全体をやり直すうえ、`dev.sh rebuild` は常に `--no-cache` を付けている。

先の調査で挙げた改善案を 1 つずつ計測し、効果が高くリスクが低いものだけを採用する。他セッションの作業は終わっており、最後に lxde-dev を作り直してよいことをユーザーに確認済み。

## 計測の方法

- 計測ビルドは別タグで行う: `docker build --no-cache --progress=plain -t lxde-dev-exp -f <試験用Dockerfile> e2e/`。`time` で全体の時間を取り、ログは scratchpad に保存する。
- 試験用 Dockerfile は scratchpad に置く。コンテキストは `e2e/` のままにする（`-f` で指定する）。
- ビルドは同時に走らせない（I/O を奪い合うため）。
- ベースライン: 履歴の 1035 秒（apt レイヤー）、全体で約 18 分。条件をそろえる必要が出た場合に限り、ベースラインを測り直す。

## 試す項目と採否の基準

| # | 項目 | 計測内容 | 見込み |
|---|---|---|---|
| 1 | `eatmydata` + `PKGSYSTEM_ENABLE_FSYNC=0` | 旧ベースのまま `--no-cache` でフルビルドする | 採用。HDD 上の fsync を消す。ビルド時だけの設定なので実行時への影響はない |
| 2 | ベースを更新する（`docker pull debian:trixie`、今のベースは 2026-02 版） | 1 に加えてフルビルドする | 採用。必須パッケージ 23 個の上書きアップグレード（約 2 分）がなくなる |
| 3 | apt レイヤーを分ける（①X/LXDE/フォント/ロケール ②ビルドツールと -dev ③PackageKit・AppStream と 2 回目の `apt-get update` ④デバッグツール） | (a) 分けたときのフルビルドの時間（悪化しないか）(b) ④にパッケージを 1 つ足したときの再ビルド時間 | 総時間の悪化が小さければ採用 |
| 4 | パッケージの追加は末尾の「追加用レイヤー」で行う運用（Dockerfile にコメントで明記） | 3(b) と同じ | 採用 |
| 5 | `dev.sh rebuild` の `--no-cache` をやめ `build --pull` にする。`rebuild --no-cache` で従来の動作も選べるようにする | キャッシュが効いた状態での rebuild の時間 | 採用 |
| 6 | `ARG UID/GID` を apt の後ろ（useradd の直前）へ移す | `--build-arg UID=1001` で apt レイヤーが CACHED になるか | 採用 |
| 7 | 重いパッケージを外す（fonts-noto-cjk、valgrind、imagemagick） | ビルドはしない。ログから削減量を見積もる（fonts 約 140 秒など） | 不採用の見込み。機能が変わる（日本語表示、デバッグ、`tools/screenshot.sh` の `import`）ため。見積もりだけをレポートに書く |
| 8 | ビルドの同時実行を防ぐ（`dev.sh` の up/rebuild を `flock` で囲む） | 動作確認のみ | 単純なので採用 |

採否の基準: 計測で効果があり、イメージの中身（入るパッケージと実行時の設定）が変わらないこと。2 回目の `apt-get update` が `appstream` を入れたあとに走ることも条件にする（DEP-11 を取得するため）。

## 変更するファイル

- `e2e/Dockerfile`: eatmydata と fsync 抑止、レイヤーの分割、末尾に追加用レイヤー、ARG の移動。eatmydata は最初のレイヤーで入れ、以降の `apt-get install` を `eatmydata` 経由にする。
- `e2e/dev.sh`: `rebuild` の動作変更、`flock`、ヘルプの文言。
- `e2e/README.md`: パッケージ追加の手順と rebuild の説明（記述があれば更新する）。

## 検証

1. 最終的な Dockerfile で `./e2e/dev.sh rebuild --no-cache` を実行し、フルビルドの時間を計測する（lxde-dev を作り直す。ユーザー確認済み）。
2. イメージの中身が変わっていないことを確認する: 旧イメージと新イメージの `dpkg-query -W` 一覧を比べ、差がバージョン違いだけであること。DEP-11 カタログ（`/var/lib/apt/lists/*Components*`、`*icons*`）があることも確認する。
3. `./e2e/dev.sh test` で E2E テスト（test_environment.py、test_app_lxde_software.py）がすべて通ること。
4. 末尾の追加用レイヤーにダミーのパッケージを 1 つ足し、再ビルドが数十秒で終わることを確認したら元に戻す。
5. 後片付け: `lxde-dev-exp` タグと試験用コンテナを削除する。

## 成果物

- レポート `report/<ts>_container_build_speedup.md`（CLAUDE.md の規則に従う）
  - 各項目の計測結果の表、採否と理由、再現手順、環境情報（HDD、32 コア、31GB）
  - 参照: `report/2026-12-11_234142_e2e_environment_setup.md`
  - このプランを `attachment/<name>/plan.md` として添付し、ビルドログの要点も添付する
- 区切りごとに git commit する
