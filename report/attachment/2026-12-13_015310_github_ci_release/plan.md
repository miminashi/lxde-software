# GitHub に CI/CD とリリースを整備する

## Context

いまは deb のビルド (`packaging/build-deb.sh`) と E2E (`e2e/clean/run.sh`) を手元で回しているだけで、GitHub には何も自動化がなく、配布物 (deb) もない。README のインストール手順は「自分でビルドして deb を作る」になっている。

ユーザーの決定:
- CI は push と PR ごとに、ビルド・lintian・メタデータ検証に加えて **素の Debian の E2E (e2e/clean の 3 シナリオ)** を回す。開発用 E2E は回さない
- 配布は **GitHub Releases に deb を添付**。`v*` タグの push でリリースを作る
- 整備後、**v0.1.0 のリリースまで出す** (main とタグの push を含む)

## 変更内容

### 1. ビルドの検証を厳しくする (手元と CI で同じになるように)
- `packaging/build-deb.sh`: lintian の `|| true` をやめ、`--fail-on error,warning` にする (info/pedantic は表示だけ)。今の deb は指摘ゼロなので通る
- `debian/rules` の `override_dh_auto_test`: `appstreamcli validate --no-net data/io.github.miminashi.LxdeSoftware.metainfo.xml` を足す
- `debian/control`: Build-Depends に `appstream <!nocheck>` を足す (ビルド用イメージは debian/control から作るので自動で入る)

### 2. バージョンの整合チェック `packaging/check-version.sh [tag]`
- `meson.build` の version、`debian/changelog` の先頭バージョン (`dpkg-parsechangelog` を使わず sed で読む。ランナーに dpkg-dev が要らないように)、metainfo の先頭の `<release version>` が一致することを確かめる
- タグを渡したら、`v<version>` と一致することも確かめる
- CI でも毎回実行する (バージョンを上げ忘れたファイルを早めに見つける)

### 3. `.github/workflows/ci.yml`
- トリガー: `push` (main)、`pull_request`、`workflow_dispatch`、`workflow_call` (リリースから呼ぶ)
- job `build` (ubuntu-24.04):
  - `packaging/check-version.sh`
  - `packaging/build-deb.sh` (手元と同じく Docker の debian:trixie でビルド・lintian)
  - `dist/*.deb` (dbgsym を含む) を artifact `deb` としてアップロード
- job `e2e-clean` (needs: build):
  - artifact をダウンロードして `dist/` に置き、`./e2e/clean/run.sh` (3 シナリオ)
  - `e2e/artifacts/clean` (スクリーンショット・ログ) を `if: always()` でアップロード
  - timeout 45 分
- concurrency で、同じブランチの古い実行は取り消す
- README の先頭に CI バッジを足す

### 4. `.github/workflows/release.yml`
- トリガー: `push` の `tags: ['v*']`
- job `ci`: `uses: ./.github/workflows/ci.yml` (ビルドと E2E が通ったものだけを出す)
- job `release` (needs: ci、`permissions: contents: write`):
  - `packaging/check-version.sh "$GITHUB_REF_NAME"`
  - artifact `deb` をダウンロードし、本体の deb だけを添付する (dbgsym は付けない)。`SHA256SUMS` を作って一緒に添付する
  - リリースノートは `debian/changelog` の先頭エントリの箇条書きから作り、インストール方法 (`sudo apt install ./lxde-software_<ver>_amd64.deb`) を添える
  - `gh release create "$GITHUB_REF_NAME" --title "lxde-software <ver>" --notes-file ... <deb> SHA256SUMS`

### 5. README
- 「インストール」を、Releases から deb をダウンロードして `sudo apt install ./...deb` する手順に変える。`wget` で取る例を載せる
- 自分でビルドする手順 (`packaging/build-deb.sh`) は「ソースからビルドする」として残す
- 「リリースの手順」を短く足す: 3 か所のバージョンを上げる → `packaging/check-version.sh` → コミットしてタグ `v<ver>` を push

### 6. push とリリース
- コミット → main を push → CI が通ることを `gh run watch` で確かめる
- 通ったら `v0.1.0` タグを作って push → release workflow → Release ができたことを確かめる

### 7. レポート
- `report/<timestamp>_github_ci_release.md` に、構成・実行時間・CI の URL・Release の URL・確認結果をまとめ、plan.md を添付する

## 検証

1. 手元で `packaging/build-deb.sh` が通る (lintian を厳しくしても指摘ゼロ、appstreamcli validate が通る)
2. `packaging/check-version.sh` と `packaging/check-version.sh v0.1.0` が通り、`v0.1.1` では失敗する
3. ワークフローの書式を actionlint (Docker の `rhysd/actionlint`) で確かめる
4. main の push で CI の `build` と `e2e-clean` の両方が成功する (E2E のスクリーンショットが artifact に入っている)
5. `v0.1.0` のタグで Release ができ、deb と SHA256SUMS が付いている。ダウンロードした deb の sha256 が一致する
6. Release からダウンロードした deb を実機 (`ssh debian@lxde-real`) に入れ、アプリが起動してアイコンが出ることを確かめる
