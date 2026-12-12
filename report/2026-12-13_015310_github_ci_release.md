# GitHub の CI/CD とリリースの整備レポート

- **実施日時**: 2026年12月13日 01:53

## 添付ファイル

- [実装プラン](attachment/2026-12-13_015310_github_ci_release/plan.md)
- [Release の deb を実機に入れたときのゲーム一覧](attachment/2026-12-13_015310_github_ci_release/real-machine-release-deb.png)

## 前提・目的

- 背景: deb のビルドと E2E を手元で回しているだけで、GitHub には自動化も配布物もなかった。README のインストール手順は「自分で deb をビルドする」だった
- 目的: push と PR ごとにビルドと素の Debian の E2E を回し、タグの push で deb を GitHub Releases に出す。最初のリリース v0.1.0 まで出す
- ユーザーの決定: CI では素の Debian の E2E (e2e/clean) を回し、開発用 E2E は回さない。配布は GitHub Releases に deb を添付する (apt リポジトリは作らない)

## 環境情報

- CI: GitHub Actions の `ubuntu-24.04` ランナー。ビルドと E2E は、手元と同じスクリプトで Docker の `debian:trixie` 上で行う
- 手元: Docker が使える開発マシン (sudo なし)
- 実機: Debian 13.8 (trixie)、LXDE、2 CPU、メモリ 3.4 GiB ([実機の詳細](2026-12-13_013104_real_machine_icon_fix.md))

## 作ったもの

| ファイル | 内容 |
|---|---|
| `.github/workflows/ci.yml` | main への push・PR・手動・リリースからの呼び出しで実行。job `build` (バージョンの整合、`packaging/build-deb.sh`、deb を artifact に) と job `e2e-clean` (`./e2e/clean/run.sh` の 3 シナリオ、スクリーンショットとログを artifact に) |
| `.github/workflows/release.yml` | `v*` タグで実行。ci.yml を呼んでビルドと E2E を通してから、タグとバージョンの整合を確かめ、deb と `SHA256SUMS` を添付した Release を作る。リリースノートは `debian/changelog` の先頭のエントリから作る |
| `packaging/check-version.sh` | `meson.build`・`debian/changelog`・metainfo のバージョンがそろっているか (タグを渡せばタグとも) を確かめる |
| `packaging/build-deb.sh` | lintian の error・warning で失敗するようにした (前は `|| true`) |
| `debian/rules`・`debian/control` | ビルド時のテストに `appstreamcli validate --no-net` (metainfo の検証) を足し、Build-Depends に `appstream <!nocheck>` を足した |
| `README.md` | CI バッジ、Releases からのインストール手順、「ソースからビルドする」「CI」「リリースの手順」 |

## 再現方法

1. 手元でのビルドと検証
   ```bash
   packaging/check-version.sh            # 0.1.0
   packaging/check-version.sh v0.1.1     # タグが合わないので失敗する
   packaging/build-deb.sh                # lintian の指摘ゼロ、metainfo の検証も通る
   docker run --rm -v "$PWD:/repo" -w /repo rhysd/actionlint:latest -no-color
   ```
2. main に push すると CI が動く。結果は `gh run list` / `gh run view <id>` で見る
3. リリース
   ```bash
   git tag v0.1.0 && git push origin v0.1.0
   gh run watch <Release の run id>
   gh release download v0.1.0 && sha256sum -c SHA256SUMS
   ```
4. 実機での確認: Release の deb を実機でダウンロードし、[実機レポート](2026-12-13_013104_real_machine_icon_fix.md) の `ls-repro.sh` で、入れる前の状態から入れ直して起動する

## 結果

- check-version.sh: 3 か所がそろっているときは通る。changelog だけ 0.2.0 にしたコピーと、タグ `v0.1.1` では失敗する
- actionlint: 指摘なし
- CI (main の push、[run 48998885590](https://github.com/miminashi/lxde-software/actions/runs/48998885590)): 全体で 5 分 17 秒
  - deb のビルド: 1 分 14 秒
  - E2E (素の Debian): 3 分 58 秒。`fresh_install`・`manual_apt_update`・`upgrade_running_packagekitd` がすべて PASS
  - artifact: `deb` と `e2e-clean-artifacts` (スクリーンショットとログ)
- Release ([run 48999466463](https://github.com/miminashi/lxde-software/actions/runs/48999466463)): CI (ビルド 1 分 14 秒、E2E 4 分 21 秒) のあとに Release を作った
  - <https://github.com/miminashi/lxde-software/releases/tag/v0.1.0>
  - 添付: `lxde-software_0.1.0_amd64.deb` と `SHA256SUMS`。ダウンロードした deb の sha256 が一致した
- 実機: Release の deb を実機でダウンロードし (sha256 一致)、入れる前の状態から入れると、起動後約 24 秒でカタログとアイコンを取得し、2045 件のアプリすべてにアイコンが出た

![Release の deb を実機に入れたとき](attachment/2026-12-13_015310_github_ci_release/real-machine-release-deb.png)

## 参照した過去のレポート

- [実機でアイコン取得の修正を確かめたレポート](2026-12-13_013104_real_machine_icon_fix.md)
- [素の Debian の E2E でアイコンが歯車になる原因を調べたレポート](2026-12-12_175936_clean_debian_e2e.md)
