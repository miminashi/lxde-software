# アプリ名・紹介文のローカライズ表示 調査・対応レポート

- **実施日時**: 2026年12月12日 12:28 (JST)

## 添付ファイル

- [実装プラン](attachment/2026-12-12_122843_localized_app_names/plan.md)
- 画面: [Aisleriot の詳細 (名前・紹介文が日本語)](attachment/2026-12-12_122843_localized_app_names/aisleriot-details.png) / [「ソリティア」で検索](attachment/2026-12-12_122843_localized_app_names/search-japanese.png)

## 前提・目的

- gnome-software では、アプリ名と 1 行紹介が日本語で表示される (例: 「Aisleriot ソリティア」)。lxde-software の E2E 環境 (noVNC) では英語のまま (「Aisleriot Solitaire / Play many different solitaire games」) だった
- 目的: 原因を調べ、日本語の翻訳があるアプリは日本語で表示されるようにする

## 参照した過去のレポート

- [lxde-software 初期スコープ実装レポート](2026-12-11_234408_lxde_software_initial_scope.md)
- [Debian stable でのスクリーンショット表示 (最新カタログによる補完) 実装レポート](2026-12-12_013339_debian_screenshot_catalog_fallback.md)
- [E2E 環境構築レポート](2026-12-11_234142_e2e_environment_setup.md)

## 環境情報

- ホスト: Ubuntu 24.04.3 LTS (x86_64, カーネル 6.8.0-147-generic)、Docker
- E2E コンテナ `lxde-dev`: Debian 13 (trixie)、LXDE、libappstream5 1.0.5-1、GTK 3.24.49-3
- コンテナ全体のロケールは `LANG=C.UTF-8` (`e2e/Dockerfile` の `ENV`)。`ja_JP.UTF-8` は `locale-gen` で生成済み

## 調査結果

- **原因はアプリではなく、E2E コンテナのロケール**。アプリは `app/main.c` で `setlocale (LC_ALL, "")` を呼んでいて、`AsPool` も `AsMetadata` も既定でプロセスのロケールに従う
- Debian のカタログ (DEP-11) には翻訳が入っている。例: `sol.desktop` の `Name` / `Summary` に `ja:` がある
- Python (gi) で `AsPool` を読み込んで確かめた結果:

| LANG | pool locale | 名前 / 紹介文 |
|---|---|---|
| `C.UTF-8` | `C` | Aisleriot Solitaire / Play many different solitaire games |
| `ja_JP.UTF-8` | `ja_JP` | Aisleriot ソリティア / いろいろなソリティアゲームを楽しんでください |

- 最新カタログを読む `AsMetadata` (`app/ls-media-catalog.c`) も、`ja_JP.UTF-8` では既定のロケールが `ja-JP` になる。スクリーンショットのキャプションも翻訳があれば日本語になるので、修正は要らない
- Aisleriot の説明文 (Description) は英語のまま表示される。システムのカタログにも配布元の最新カタログにも `ja` の訳がない (he, de, zh-CN など 50 言語ほどはある) ので、`C` で表示するのが正しい
- 日本語のデスクトップ (`/etc/default/locale` が `ja_JP.UTF-8`) では、**アプリのコードを変えなくても**名前・紹介文が日本語になる

## 対応内容

アプリのコードは変えていない。E2E テストだけを変えた (`e2e/tests/test_app_lxde_software.py`)。

- `app` fixture で、本アプリを `env LANG=ja_JP.UTF-8` 付きで起動する。日本語のデスクトップと同じ条件で確かめるため。コンテナ全体の `LANG` は、他のテストや別セッションが管理する環境側に影響しないように変えていない
- `test_localized_name` を追加した:
  - 「aisleriot」で検索して詳細を開くと、名前が「Aisleriot ソリティア」、紹介文が「いろいろなソリティアゲームを楽しんでください」になる
  - 「ソリティア」(日本語) で検索しても、Aisleriot が見つかる
- noVNC の手動確認用 `lxde-software-manual` も `LANG=ja_JP.UTF-8` で起動し直した

## 再現方法

1. 日本語ロケールでアプリを起動する
   ```bash
   ./e2e/dev.sh exec env LANG=ja_JP.UTF-8 run_app.sh --name lxde-software-manual /work/build/app/lxde-software
   ```
2. 「aisleriot」または「ソリティア」で検索し、一覧と詳細の名前・紹介文を見る
3. E2E テスト (手動確認用のアプリが動いていると、同じアプリ ID の新しいプロセスがそちらへ処理を渡して終了してしまう。先に止めておく)
   ```bash
   ./e2e/dev.sh exec stop_app.sh lxde-software-manual
   ./e2e/dev.sh test
   ```

## 結果

- `./e2e/dev.sh test` で **23 件すべて成功** (アプリ 15 件 + 環境 8 件、134 秒)。既存のテストも日本語ロケールのまま通った。galculator の名前は日本語でも `galculator` なので、テストの定数は変えていない。アプリのログに CRITICAL / WARNING はない
- 画面で目視確認した。詳細と検索結果で、名前と紹介文が日本語になっている (添付の画面を参照)

## 補足・残っている課題

- UI の固定文字列 (「探す」「インストール」など) は日本語で直接書いている。英語など他の言語のデスクトップで使うには、gettext で翻訳できるようにする必要がある
- カタログに `ja` の訳がない項目 (今回の説明文など) は英語になる。gnome-software も同じ動きをする
- E2E 環境の LXDE デスクトップ自体を日本語にするかは決めていない (今回はアプリだけを日本語ロケールで起動している)
