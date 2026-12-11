# E2E コンテナビルド高速化レポート

- **実施日時**: 2026年12月12日 00:55〜01:26 (JST)

## 添付ファイル

- [実装プラン](attachment/2026-12-12_012606_container_build_speedup/plan.md)
- [各ビルドの所要時間 (ログ抜粋)](attachment/2026-12-12_012606_container_build_speedup/build_timings.md)

## 前提・目的

- 背景: `e2e/Dockerfile` のフルビルドは毎回 17〜18 分かかっていた (buildx 履歴では 3 回とも約 1035 秒)。パッケージを 1 つ足すだけで全体をやり直し、`dev.sh rebuild` は常に `--no-cache` だった。
- 原因の分析: 時間の大半は最初の `apt-get install` レイヤー (582 パッケージ) で使われていた。ダウンロードは 416MB で 9 秒しかかからず、残りは HDD 上での dpkg の展開と設定 (fsync による I/O 待ち) だった。ビルド中の I/O pressure は約 50%。
- 目的: 改善案を 1 つずつ計測し、効果が高くリスクが低いものを採用する。
- 採用の条件: イメージの中身 (入るパッケージ、実行時の設定) が変わらないこと。E2E テストがすべて通ること。
- 参照レポート: [E2E 環境構築](2026-12-11_234142_e2e_environment_setup.md)

## 環境情報

- ホスト: Ubuntu (kernel 6.8.0-147-generic)、QEMU 仮想マシン、32 vCPU、メモリ 31GB
- ストレージ: `/var/lib/docker` は回転ディスク (ROTA=1、2TB、LVM 上の ext4、使用率 80%)
- Docker 28.5.2 (overlay2、BuildKit / buildx v0.29.1)、docker compose 2.40.3
- ベースイメージ: `debian:trixie`。旧版は 2026-02-02 作成、更新後は 2026-11-23 作成

## 結果

計測はいずれも `--no-cache` を付けないかぎり同じ条件で、ビルドを同時に走らせずに行った。

| # | 項目 | 計測 | 結果 | 採否 |
|---|---|---|---|---|
| 0 | ベースライン (旧 Dockerfile) | フルビルド | apt レイヤー 1038 秒、全体 約 18 分 | — |
| 1 | `eatmydata` 経由の `apt-get install` と `PKGSYSTEM_ENABLE_FSYNC=0` (ARG) | フルビルド (旧ベース) | apt レイヤー **256 秒**、全体 **303 秒** (約 3.6 倍速) | **採用** |
| 2 | ベースイメージの更新 (`docker pull` / `build --pull`) | 1 に加えてフルビルド | 上書きアップグレードが 23 → 5 パッケージ。apt レイヤー 180 秒、全体 **226 秒** | **採用** (`rebuild` で `--pull`) |
| 3a | apt レイヤーを 3 つに分ける (デスクトップ / ビルド・デバッグ / PackageKit・DEP-11) | フルビルド | 全体 239 秒 (+13 秒、+6%)。内訳は 129 秒 / 62 秒 / 19 秒 | **採用** |
| 3b/4 | 末尾の「追加パッケージ」レイヤーで足す運用 | `tree` を 1 つ足して再ビルド | **26 秒** (従来は全体をやり直すので約 18 分) | **採用** |
| 5 | `dev.sh rebuild` の `--no-cache` をやめて `--pull` にする | 変更なしで再ビルド | **7 秒** | **採用** (`rebuild --no-cache` で従来どおりにも使える) |
| 6 | `ARG UID/GID` を apt の後ろへ移す | `UID=1001` でビルド | apt の 3 レイヤーはすべて CACHED、20 秒 | **採用** |
| 7 | 重いパッケージを外す | ログから見積もり (ビルドなし) | 展開時間は fonts-noto-cjk 約 140 秒、valgrind・imagemagick・mesa 等が各数十秒 (いずれも eatmydata なしの値) | **不採用**。日本語表示、デバッグ、`screenshot.sh` (`import`) の機能が変わるため。eatmydata で全体が速くなり、削減の余地も小さくなった |
| 8 | ビルドの排他 (`flock`) | ロックを持った状態で `dev.sh up` | 「別のビルドの完了を待っています」と表示して待ち、解放後に続行した | **採用** |

### 最終構成での検証

- `./e2e/dev.sh rebuild --no-cache` (フルビルド、コンテナ作り直し、デスクトップ起動待ちまで): **257 秒** (従来は約 18 分 + 起動)
- パッケージ一覧 (`dpkg-query -W`) を旧イメージと比べた。差は `eatmydata` と `libeatmydata1` の追加だけで、656 → 658 パッケージ。イメージサイズは 1.82GB → 1.81GB。
- DEP-11 カタログ (`*_dep11_Components-amd64.yml.gz`、`icons-48x48/64x64/128x128`) があることを確認した。
- 実行時の環境に `PKGSYSTEM_ENABLE_FSYNC` と `LD_PRELOAD` が残っていないことを確認した。
- `./e2e/dev.sh test`: **21 passed** (93.9 秒)

### 補足

- eatmydata を使っても、旧ベースでは必須パッケージ (perl-base、libc6、util-linux、dpkg) の上書きアップグレードに約 90 秒かかっていた。ベースを更新すると消える。今後は `rebuild` が毎回 `--pull` するので、ずれにくい。
- フルビルドの残り約 4 分は、ほぼ dpkg の展開 (580 パッケージ) と設定である。
- 既存の不具合を 1 つ修正した。`dev.sh` は冒頭で `cd` するため、`./e2e/dev.sh` のように相対パスで起動すると `"$0"` (`rebuild` 内の `"$0" up` と help) が見つからなかった。冒頭で `realpath` した `SELF` を使うようにした。

## 変更内容

- `e2e/Dockerfile`
  - `ARG PKGSYSTEM_ENABLE_FSYNC=0` を追加し、`apt-get install` を `eatmydata` 経由にした。
  - apt を 3 レイヤーに分け、末尾に追加用レイヤーをコメントで用意した。アイコンテーマのレイヤーは 1 に統合した。
  - `ARG UID/GID` を useradd の直前に移した。
- `e2e/dev.sh`
  - `rebuild` は `build --pull` に変え、`--no-cache` などの引数をそのまま渡すようにした。
  - ビルドを `flock` で排他するようにした。
  - `up` は `build` のあとに `up -d` を実行する形にした。
  - `$0` を `SELF` (絶対パス) に置き換えた。
- `e2e/README.md`: `rebuild` の説明と、パッケージを足す手順を追記した。

## 再現方法

1. 計測用の Dockerfile を作り、別タグでフルビルドする (動いているコンテナには影響しない)
   ```bash
   cd /home/ubuntu/projects/lxde-software
   time docker build --no-cache --progress=plain -t lxde-dev-exp -f <Dockerfile> e2e/ > build.log 2>&1
   grep -E '^#[0-9]+ DONE [0-9.]{2,}s' build.log
   ```
2. レイヤーごとのキャッシュの効き方を確かめる
   ```bash
   docker build --progress=plain --build-arg UID=1001 --build-arg GID=1001 -t lxde-dev-exp e2e/ 2>&1 | grep -c CACHED
   ```
3. 最終確認
   ```bash
   time ./e2e/dev.sh rebuild --no-cache
   ./e2e/dev.sh test
   ```
4. ビルドの時間がかかっている箇所の調べ方 (dpkg の各行の間隔を長い順に並べる)
   ```bash
   grep -E '^#6 [0-9.]+ ' build.log | awk '{t=$2; if(p!="") printf "%.1f\t%s\n", t-p, prev; p=t; prev=$0}' | sort -rn | head
   ```
