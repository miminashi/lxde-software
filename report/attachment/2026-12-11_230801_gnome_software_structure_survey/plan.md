# gnome-software ソース取得・構成調査プラン

## Context

LXDE 向けの軽量な gnome-software 代替を実装するにあたり、本家 gnome-software の構成（ディレクトリ構造、プラグイン機構、バックエンド連携、依存ライブラリ、UI 構成）を把握し、どこを参考にし、どこを削れば軽量化できるかを判断する材料を得る。結果は CLAUDE.md のレポート作成ルールに従ってレポートにまとめる。

## 手順

1. **ソース取得**（CLAUDE.md の「外部ソースコードの扱い」に従う）
   - `mkdir -p src && git clone --depth 1 https://gitlab.gnome.org/GNOME/gnome-software.git src/gnome-software`
   - 取得したコミットハッシュ・最新タグ（`git -C src/gnome-software log -1`、`git describe --tags`）を記録

2. **構成調査**（読み取りのみ。必要に応じ Explore エージェントで並行調査）
   - トップレベル構成: `meson.build`, `meson_options.txt`, `lib/`, `src/`, `plugins/`, `po/`, `data/`, `doc/`, `tests` 相当
   - ビルド・依存: `meson.build` / `meson_options.txt` から必須・任意依存（GTK4, libadwaita, AppStream, PackageKit, flatpak, fwupd, malcontent 等）とビルドオプションを一覧化
   - コアライブラリ `lib/`: `GsPlugin`, `GsPluginLoader`, `GsApp`, `GsAppList`, `GsPluginJob*` の役割と関係
   - プラグイン `plugins/`: 各プラグイン（packagekit, flatpak, fwupd, appstream/`gs-appstream`, snap, rpm-ostree 等）の役割と、最低限必要なもの
   - UI `src/`: メインウィンドウ、ページ（overview/installed/updates/details/search）、`.ui` / Blueprint ファイルの構成
   - 規模感: `find`/`wc -l` で言語別・ディレクトリ別の行数
   - データフロー: 起動 → プラグインロード → AppStream メタデータ読み込み → 検索/一覧 → インストール（PackageKit 経由）の流れ

3. **軽量代替への示唆を整理**
   - LXDE（GTK3 系、軽量）環境での重い依存（GTK4/libadwaita、常駐デーモン動作、flatpak/fwupd 等）
   - 代替実装で流用できる考え方（AppStream + PackageKit 直接利用など）と省略候補

4. **レポート作成**
   - タイムスタンプ取得: `TZ=Asia/Tokyo date +%Y-%m-%d_%H%M%S`
   - ファイル: `report/<timestamp>_gnome_software_structure_survey.md`
   - セクション: タイトル（日本語）・実施日時 / 添付ファイル / 前提・目的 / 環境情報（ホスト OS、取得コミット）/ 再現方法（clone・調査コマンド）/ 調査結果（構成・依存・プラグイン・UI・データフロー・規模）/ 軽量代替への示唆
   - プランモードで作業するためプランファイルを添付:
     `mkdir -p report/attachment/<レポートファイル名>/ && cp /home/ubuntu/.claude/plans/gnome-software-src-sharded-fern-of-92464182-d3db-478c-9d6c-5a26b7605137.md report/attachment/<レポートファイル名>/plan.md`

## 検証

- `src/gnome-software` に clone されており、`git -C src/gnome-software log -1` が成功する
- レポートのファイル名・日時が `date` コマンド出力と一致し、CLAUDE.md の必須セクション（前提・目的、環境情報、再現方法、添付ファイル）がそろっている
- `report/attachment/<レポートファイル名>/plan.md` が存在し、レポートからの相対リンクが正しい
