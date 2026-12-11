# gnome-software ソースコード構成調査レポート

- **実施日時**: 2026年12月11日 23:08 (JST)

## 添付ファイル

- [実装プラン](attachment/2026-12-11_230801_gnome_software_structure_survey/plan.md)

## 前提・目的

- 背景: LXDE で使える軽量な gnome-software 代替を実装するため、本家の設計を把握したい
- 目的: gnome-software のディレクトリ構成・依存ライブラリ・プラグイン機構・UI 構成・データフローを調査し、軽量代替で流用できる設計と省略できる部分を洗い出す
- 前提条件: ソースは CLAUDE.md のルールに従い `src/gnome-software` に取得する。ビルドは行わず、静的調査のみとする

## 環境情報

- ホスト: Ubuntu 24.04.3 LTS (x86_64)
- 調査対象: gnome-software master (`meson.build` 上のバージョン `52.alpha`、直近の安定版は NEWS 上 51.1 / 2026-10-22)
- 取得コミット: `9798c89f58be3fe00e6fcb088c9909ab18a4a9b4` (2026-12-11, "Update Georgian translation")
- 取得方法: shallow clone (`--depth 1`)。タグがないため `git describe` は使用不可

## 再現方法

1. ソース取得
   ```bash
   mkdir -p src
   git clone --depth 1 https://gitlab.gnome.org/GNOME/gnome-software.git src/gnome-software
   git -C src/gnome-software log -1 --format='%H %cd %s'
   ```
2. 依存関係・ビルドオプションの確認
   ```bash
   cd src/gnome-software
   grep -n "dependency(" meson.build
   grep -n "option(" meson_options.txt
   ```
3. 規模の集計
   ```bash
   for p in plugins/*/; do printf "%s %s\n" "$(find $p -name '*.[ch]' | xargs cat | wc -l)" "$p"; done | sort -rn
   ```
4. プラグイン API・ロード順の確認
   ```bash
   grep -nE "\(\*\s*\w+" lib/gs-plugin.h
   grep -rn "gs_plugin_add_rule" plugins/
   grep -on "pk_task_[a-z_]*\|pk_client_[a-z_]*" plugins/packagekit/gs-plugin-packagekit.c | cut -d: -f2 | sort | uniq -c | sort -rn
   ```

## 調査結果

### 1. トップレベル構成

| ディレクトリ | 内容 |
|---|---|
| `lib/` | コアライブラリ（libgnomesoftware）。アプリモデル、プラグイン API、プラグインローダ、ジョブ、AppStream 処理 |
| `plugins/` | バックエンドプラグイン（共有ライブラリ `.so` として動的ロード） |
| `src/` | GTK4 / libadwaita の UI アプリ本体（ページ、ダイアログ、ウィジェット、`.ui` ファイル） |
| `data/` | GSettings スキーマ、metainfo、アイコン、polkit ポリシー、bash 補完 |
| `po/`, `help/`, `doc/` | 翻訳、ユーザヘルプ、API ドキュメント |
| `subprojects/` | meson のフォールバック依存（appstream, gtk, libadwaita, libxmlb, malcontent 等） |
| `build-aux/`, `contrib/`, `tests/` | ビルド補助、補助スクリプト、テストデータ |

### 2. 規模（`.c` / `.h` の行数）

| 範囲 | ファイル数 (.c) | 行数 |
|---|---:|---:|
| `lib/` | 56 | 約 50,700 |
| `src/` | 67（+ `.ui` 51 個） | 約 44,800 |
| `plugins/` | 47 | 約 49,700 |
| **合計** | | **約 145,000** |

プラグイン別（行数の多い順）:

| プラグイン | 行数 | 役割 |
|---|---:|---|
| flatpak | 12,509 | Flatpak アプリの管理 |
| packagekit | 8,349 | PackageKit 経由のディストリパッケージ管理 |
| rpm-ostree | 4,845 | Fedora Silverblue 等 |
| systemd-sysupdate | 4,622 | systemd-sysupdate による OS 更新 |
| snap | 3,140 | Snap パッケージ |
| core | 3,030 | appstream / generic-updates / os-release / provenance / blocklist |
| fwupd | 2,907 | ファームウェア更新 |
| dummy | 2,536 | テスト用 |
| epiphany | 1,920 | Web アプリ |
| eos-updater | 1,662 | Endless OS |
| その他 | 各 300〜900 | fedora-*, dkms, opensuse-distro-upgrade, repos, malcontent, modalias, dpkg |

### 3. 依存ライブラリ（`meson.build`）

- **必須**: glib ≥ 2.76、gtk4 ≥ 4.17.5、libadwaita-1 ≥ 1.8.alpha、appstream ≥ 0.16.4、libxmlb ≥ 0.3.22、gdk-pixbuf、json-glib、libsoup-3.0、gsettings-desktop-schemas
- **オプション（プラグインごと）**: packagekit-glib2 ≥ 1.2.5、polkit、flatpak ≥ 1.14.1 + ostree、fwupd ≥ 1.6.2、malcontent、rpm-ostree、snapd-glib、gudev、mogwai、sysprof
- 既定で有効なもの: packagekit, polkit, fwupd, flatpak, malcontent, webapps, gudev, tests, man, gtk_doc
- 既定で無効なもの: snap, rpm_ostree, eos_updater, apt (URL ハンドラ), external_appstream, dkms, systemd-sysupdate, mogwai

### 4. コアアーキテクチャ（`lib/`）

- **`GsApp` / `GsAppList`**: アプリ 1 件とその一覧のモデル。ID・名前・状態・アイコン・パッケージ名・サイズ等をプラグインが段階的に埋める
- **`GsPlugin`**（`lib/gs-plugin.h`）: プラグイン基底クラス。主な仮想関数は以下のとおり（すべて GIO 非同期の `*_async` / `*_finish` の組）
  - ライフサイクル: `setup`, `shutdown`, `reload`
  - 検索・取得: `list_apps`（検索・インストール済み・更新・カテゴリ等の問い合わせを `GsAppQuery` で表現）, `refine`（不足情報の補完）, `refine_categories`
  - 操作: `install_apps`, `uninstall_apps`, `update_apps`, `launch`, `refresh_metadata`
  - リポジトリ: `install/remove/enable/disable_repository`
  - OS 更新: `list_distro_upgrades`, `download_upgrade`, `trigger_upgrade`, オフライン更新関連
  - 変換: `file_to_app`（ローカルの .deb 等）, `url_to_app`（`appstream:` / `apt:` URL）
- **`GsPluginJob*`**（17 種）: 上記の操作 1 つを表すジョブ。UI はジョブを `GsPluginLoader` に投げる
- **`GsPluginLoader`**: `PLUGINDIR` 内の `.so` を列挙してロードし、`gs_plugin_add_rule()` の `RUN_AFTER` / `RUN_BEFORE` / `CONFLICTS` 宣言で実行順序を決める。ジョブを各プラグインに順番に配り、結果を集約する
- **`GsJobManager`, `GsWorkerThread`**: ジョブの並行実行・キャンセル管理、プラグイン内の同期処理を専用スレッドで実行
- **その他**: `gs-appstream.c`（AppStream → GsApp 変換）, `gs-odrs-provider.c`（ODRS レビュー取得）, `gs-icon-downloader.c`, `gs-category-manager.c`, `gs-metered.c`（従量制回線の判定）

### 5. 主要プラグインの関係（Ubuntu / Debian 系で関係するもの）

```
appstream (core) ──> packagekit ──> generic-updates
       ↑                 │
dpkg (RUN_BEFORE)        └─ CONFLICTS dpkg
                     provenance ─> provenance-license
```

- **`core/appstream`**: AppStream のカタログ（システムのカタログ + `/usr/share/metainfo`・`appdata` + `/usr/share/applications`）を libxmlb でバイナリキャッシュ（silo）化し、検索・カテゴリ・詳細情報を提供する。アプリ情報の中心
- **`packagekit`**: AppStream が返した `GsApp` にパッケージ名を結び付け、PackageKit D-Bus 経由でインストール・削除・更新を行う。使用 API は `pk_client_resolve` / `get_updates` / `search_files` / `repo_enable`、`pk_task_install_packages` / `remove_packages` / `update_packages` / `install_files` / `upgrade_system` 等
- **`dpkg`**: `.deb` ファイルの情報を読む（packagekit と排他）
- **`core/generic-updates`**: 個別のアプリ以外の更新を「OS 更新」としてまとめる
- **`core/provenance` 系**: 公式リポジトリ由来かどうかの判定

### 6. UI 構成（`src/`）

- **`GsApplication` / `GsShell`**: アプリ本体とメインウィンドウ。`--mode` 等のコマンドラインオプションと `--gapplication-service`（バックグラウンド常駐）に対応
- **ページ**（`GsPage` のサブクラス）: overview, category, search, installed, updates, details, os-update, extras, loading
- **詳細画面の部品**: screenshot-carousel, description-box, app-context-bar と各 context-dialog（安全性・ストレージ・年齢レーティング・ハードウェア対応）, review 系（histogram, row, dialog）, license-tile, version-history
- **常駐系**: `gs-update-monitor.c`（定期的な更新確認と通知）, `gs-shell-search-provider.c`（GNOME Shell の検索連携）, `gs-dbus-helper.c`
- UI 定義は GtkBuilder の `.ui` ファイル（51 個）。Blueprint は使っていない

### 7. データフロー（概略）

1. 起動 → `GsPluginLoader` が `.so` プラグインをロードし、ルールに従って並べ替え → 各プラグインの `setup_async`
2. `appstream` プラグインが AppStream XML を libxmlb の silo にコンパイルしてキャッシュ
3. UI が `GsPluginJobListApps`（検索・カテゴリ・インストール済み）を発行 → appstream が `GsApp` を生成 → `refine` で packagekit 等がパッケージ状態・サイズ等を補完 → アイコン・レビューを非同期で取得
4. インストール: `GsPluginJobInstallApps` → packagekit が `pk_task_install_packages_async` を実行（権限は PackageKit + polkit が処理）→ 進捗を `GsApp` の状態・進捗として UI に反映
5. 更新: `refresh_metadata` → `list_apps(is_for_update)` → `update_apps`（オンライン更新またはオフライン更新）

## 軽量代替への示唆

### 重い・LXDE 環境に合わない要素

- **GTK4 + libadwaita**: LXDE（GTK2/GTK3 ベース）とテーマが合わず、依存も大きい。代替は GTK3 を使う想定
- **プラグインの動的ロード・ルール解決・ジョブマネージャ**: 多数のバックエンドを抽象化するための仕組み。APT/PackageKit だけに絞るなら不要
- **常駐サービス・更新モニタ・GNOME Shell 検索プロバイダ**: 常駐によるメモリ消費の主な原因。代替では常駐させず、必要なら別の軽量な通知ツールにする
- **flatpak / snap / fwupd / rpm-ostree / eos-updater / malcontent / webapps / ODRS レビュー**: オプション扱いにするか、初期スコープから外す

### 流用できる設計

- **データ源は AppStream + PackageKit の 2 本で足りる**: Ubuntu / Debian では AppStream カタログ（`appstream` パッケージが提供）で検索・カテゴリ・アイコン・説明を取得し、PackageKit（`packagekit-glib2`）でインストール・削除・更新を行う構成が gnome-software の packagekit 構成と同じ流れになる
- **libappstream（`AsPool`）を直接使う**: gnome-software は独自に libxmlb の silo を作っているが、軽量版では libappstream の `AsPool` の検索・キャッシュ機能で代わりにでき、実装量を大きく減らせる
- **`GsApp` 相当の単純なモデル**: AppStream コンポーネント ID ↔ パッケージ名 ↔ インストール状態だけを持つ小さな構造体で十分
- **PackageKit API の使い方**: `plugins/packagekit/gs-plugin-packagekit.c` と `packagekit-common.c` が resolve → install/remove/update の実装例として参考になる。権限昇格は polkit に任せられる

### 初期スコープの案

1. AppStream によるカテゴリ表示・検索・詳細表示（スクリーンショットは任意）
2. PackageKit によるインストール・削除と進捗表示
3. インストール済み一覧
4. 更新の一覧と適用（オンライン更新のみ）

## 参照した過去のレポート

- なし（本プロジェクト最初のレポート）
