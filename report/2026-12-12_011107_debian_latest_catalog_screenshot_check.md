# Debian trixie 最新カタログでのスクリーンショット表示検証レポート

- **実施日時**: 2026年12月12日 01:11 (JST)
- **種別**: 一時的な検証 (E2E 環境の Dockerfile には組み込んでいない)

## 添付ファイル

- [実装プラン](attachment/2026-12-12_011107_debian_latest_catalog_screenshot_check/plan.md)
- [検証時の画面: galculator の詳細ページ](attachment/2026-12-12_011107_debian_latest_catalog_screenshot_check/galculator-screenshots.png)

## 前提・目的

- 背景: スクリーンショット表示を追加したところ、Debian trixie のカタログにある URL はすべて 404 で、実際のスクリーンショットは 1 枚も表示されなかった
- 目的: 画像が配布元に本当にないのか、カタログの側がずれているのかを確かめる。カタログを正しいものにすれば、アプリを変えずに表示されるかを、実行中のコンテナで一時的に検証する

## 参照した過去のレポート

- [詳細ページへのスクリーンショット表示追加レポート](2026-12-12_005459_screenshots.md)

## 環境情報

- ホスト: Ubuntu 24.04.3 LTS (x86_64)、Docker
- E2E コンテナ `lxde-dev`: Debian 13 (trixie)、LXDE、AppStream 1.0.5、GTK 3.24.49、libsoup 3.6.5
- アプリ: `/work/build/app/lxde-software` (コミット `7daec76` 時点。今回コードは変えていない)

## 調査結果: 画像は存在し、ミラーのカタログが古い

### 画像の実在

ミラーのカタログから元画像の URL を 10 件選び、同じアプリのディレクトリにある他のハッシュの下に同じファイル名の画像があるかを調べた。

- カタログの URL は 10 件すべて 404
- 10 件中 9 件は、別のハッシュの下に同じファイル名の画像があり、200 で取得できた (例: World.Secrets `d0219e…` → `dc7667…`、KeePassXC `630344…` → `2567a3…`、galculator `cb62fa…` → `ef4711…`)
- Keysign の 1 件だけは、どのハッシュの下にも画像がなかった

### 2 つのカタログの比較

| カタログ | 生成日時 (`Time`) | galculator のスクリーンショット URL |
|---|---|---|
| ミラー `deb.debian.org/debian/dists/trixie/main/dep11/Components-amd64.yml.gz` (apt が取得するもの) | 2025-08-08 | `.../galculator.desktop/cb62fa632158178286c1886a3c12e9c8/...` (404) |
| 配布元 `appstream.debian.org/data/trixie/main/Components-amd64.yml.gz` | 2026-11-21 | `.../galculator.desktop/ef471192388536cdd9dc6b545de5854f/...` (200) |

- 配布元の画像は新しいカタログに合わせて作り直されている。一方、ミラーの trixie のカタログはリリース時 (2025-08) のまま更新されていない (trixie-updates には DEP-11 がない)
- そのため、apt で取得したカタログの URL が 404 になる。アプリ側の問題ではない

## 検証手順 (再現方法)

コンテナ `lxde-dev` が起動している状態で、ホストから実行する。

1. 配布元の最新カタログを取得してコンテナに渡す
   ```bash
   curl -s -o asgen-trixie.yml.gz https://appstream.debian.org/data/trixie/main/Components-amd64.yml.gz
   docker cp asgen-trixie.yml.gz lxde-dev:/tmp/asgen-trixie.yml.gz
   ```
2. apt のリストファイルの中身を差し替える (シンボリックリンク `/var/lib/swcatalog/yaml/...` はそのまま)。元のファイルは退避する
   ```bash
   docker exec lxde-dev bash -c '
   N=deb.debian.org_debian_dists_trixie_main_dep11_Components-amd64.yml.gz
   L=/var/lib/apt/lists/$N
   sudo mkdir -p /var/backups/dep11 && sudo cp -p $L /var/backups/dep11/$N.20250808
   sudo install -m 644 /tmp/asgen-trixie.yml.gz $L'
   ```
3. AppStream のキャッシュを作り直す (システムとユーザーの両方)
   ```bash
   docker exec lxde-dev bash -c '
   sudo appstreamcli refresh --force
   rm -rf ~/.cache/appstream && appstreamcli refresh --force
   appstreamcli get --details galculator.desktop | grep -A1 "Default Screenshot"'
   ```
4. アプリを起動し直して galculator の詳細を開く
   ```bash
   ./e2e/dev.sh exec stop_app.sh lxde-software-manual
   ./e2e/dev.sh exec run_app.sh --name lxde-software-manual /work/build/app/lxde-software
   ```

元に戻すには、退避したファイルを戻して手順 3 を実行する (または `./e2e/dev.sh up` でコンテナを作り直す)。

## 結果

- `appstreamcli status`: YAML 1 件、2,512 コンポーネント (差し替え前は 2,515)
- galculator の Default Screenshot URL が、新しいハッシュ (`ef4711…`) に変わった
- アプリの galculator の詳細ページで、スクリーンショット 3 枚がすべて `loaded` になり、実際の画面が表示された ([画面](attachment/2026-12-12_011107_debian_latest_catalog_screenshot_check/galculator-screenshots.png))。アイコンも引き続き表示された
- アプリのコードは変えていない。カタログが正しければ表示できることを確かめた

### つまずいた点

| 現象 | 原因 | 対応 |
|---|---|---|
| `/var/lib/swcatalog/yaml/` に最新カタログを通常のファイルとして置くと、`appstreamcli status` が `YAML: 0` になり読み込まれない | Debian の AppStream は、apt のリストファイルへのシンボリックリンクとして置かれたカタログを扱う。root で `appstreamcli refresh` を実行すると、apt のリストと突き合わせて置き場所を整理し、それ以外のファイルを削除する (置いたファイルは消えていた) | シンボリックリンクは元のままにし、リンク先の `/var/lib/apt/lists/` のファイルの中身を差し替えた |

## 注意事項・今後

- **一時的な変更**: コンテナを作り直すか、コンテナ内で `apt update` を実行すると、ミラーの古いカタログに戻る。元のカタログはコンテナ内の `/var/backups/dep11/` に退避してある
- **一般の Debian trixie ユーザーへの影響**: apt で取得するカタログは古いままなので、本家 gnome-software を含めて同じように表示されないはず。アプリ側で補うには、配布元の最新カタログを取得して URL を引き直す仕組みが必要になる (作りが重いので、今は見送る)
- **改善候補 (サムネイルのぼやけ)**: 新しいカタログのサムネイルは 224x126 しかなく、それを 400x225 の枠に引き伸ばしているためぼやける。表示サイズを画像に合わせるか、元画像を縮小して使うと改善できる
