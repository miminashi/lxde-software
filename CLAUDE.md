# CLAUDE.md

## プロジェクト概要

LXDE で使える、軽量な gnome-software の代替アプリケーションを実装するプロジェクト。

## 外部ソースコードの扱い

- 関連する他のプロジェクト（例: gnome-software、PackageKit、AppStream 等）のソースコードが必要な場合は取得して `src/` ディレクトリに置く
  - 例: `git clone https://gitlab.gnome.org/GNOME/gnome-software.git src/gnome-software`

## レポート作成ルール

- レポートはプロジェクトルート以下の `report` ディレクトリに作成する
- レポートのタイトルは日本語で記載する
- レポートには日時（分まで）を入れる
- レポートのファイル名は `yyyy-mm-dd_hhmmss_レポート名.md` にする（ファイル名のレポート名は英語）
- タイムスタンプは `TZ=Asia/Tokyo date +%Y-%m-%d_%H%M%S` コマンドで取得すること（LLM が時刻を推測してはならない）
- レポート内の日時表記は JST (日本標準時) で記載すること。システムが UTC の場合は +9 時間に変換する
- 実験やタスクの前提条件・目的は専用のセクションを設けて記載する
- 実験の再現方法（手順・コマンド等）を記載する
- 実験に際して参照した過去のレポートがある場合は、そのレポートへのリンクを記載する
- 実験レポートにはサーバ構成・ストレージ構成等の環境情報を記載する
- レポートに添付ファイル（プランファイル、ログ、スクリーンショット等）がある場合は `report/attachment/<レポートファイル名>/` ディレクトリに格納し、レポート本文から相対パスでリンクすること
  - `<レポートファイル名>` は `.md` を除いたファイル名（例: `2026-02-21_143052_lxpanel_build`）
  - リンク例: `[実装プラン](attachment/2026-02-21_143052_lxpanel_build/plan.md)`
- **プランファイルの添付（必須）**: プランモードで作業を行った場合、レポート作成時に必ず以下の手順でプランファイルを添付すること:
  1. 添付ディレクトリを作成: `mkdir -p report/attachment/<レポートファイル名>/`
  2. プランファイルをコピー: `cp /home/ubuntu/.claude/plans/<plan-name>.md report/attachment/<レポートファイル名>/plan.md`
     - `<plan-name>` はプランモード開始時に指定されたファイル名（例: `groovy-humming-candy`）
  3. レポート本文に `## 添付ファイル` セクションを設け、リンクを記載:
     ```markdown
     ## 添付ファイル

     - [実装プラン](attachment/<レポートファイル名>/plan.md)
     ```

### 例

```
report/
  2026-02-21_143052_lxpanel_build.md
  attachment/
    2026-02-21_143052_lxpanel_build/
      plan.md
```

ファイル内の例:
````markdown
# lxpanel ソースビルド検証レポート

- **実施日時**: 2026年2月21日 14:30

## 添付ファイル

- [実装プラン](attachment/2026-02-21_143052_lxpanel_build/plan.md)

## 前提・目的

lxpanel をソースからビルドし、動作を確認する。

- 背景: ディストリビューション提供版にない修正を取り込みたい
- 目的: 最新ソースからビルド・インストールし、パネルが起動することを確認する
- 前提条件: ビルド依存パッケージがインストール可能であること

## 環境情報

- ホスト: Ubuntu 24.04 (x86_64, 8GB RAM, SSD 100GB)
- デスクトップ環境: LXDE
- コンパイラ: gcc 13.x

## 再現方法

1. ビルド依存パッケージをインストール
   ```bash
   sudo apt build-dep lxpanel
   ```

2. ビルド
   ```bash
   ./autogen.sh && ./configure && make
   ```

3. インストール
   ```bash
   sudo make install
   ```
````

## Git 運用ルール

- このディレクトリは git リポジトリとして管理している
- Claude は作業の区切りごとに、ユーザーの確認なしで `git add` / `git commit` まで行ってよい
  - コミットメッセージは変更内容が分かるように簡潔に記載する
  - 秘密情報（`.env`、認証情報、`.claude/settings.local.json` 等）はコミットしない
- `git push`、ブランチの削除、`git reset --hard`・force push などの履歴を書き換える操作は、ユーザーの明示的な指示があった場合のみ行う
- `src/` 以下の外部プロジェクトのソースコードと `build/` 等のビルド成果物は `.gitignore` で除外している
