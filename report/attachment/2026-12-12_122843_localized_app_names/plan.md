# アプリ名・紹介文のローカライズ表示

## Context

gnome-software では「Aisleriot ソリティア」のように、アプリ名と 1 行紹介が日本語で表示される。lxde-software (noVNC の E2E 環境) では「Aisleriot Solitaire / Play many different solitaire games」と英語で表示されている。

調査で分かったこと:
- Debian のカタログ (DEP-11) には翻訳がある。例: `sol.desktop` の `Name: ja: Aisleriot ソリティア`
- アプリは `main.c` で `setlocale (LC_ALL, "")` を呼んでいる。`AsPool` は既定でプロセスのロケールに従う。Python (gi) で確かめた結果:
  - `LANG=C.UTF-8`: pool locale は `C` で、英語になる
  - `LANG=ja_JP.UTF-8`: pool locale は `ja_JP` で、「Aisleriot ソリティア / いろいろなソリティアゲームを楽しんでください」になる
- 英語になる原因は E2E コンテナの `ENV LANG=C.UTF-8` (`e2e/Dockerfile`)。ロケール `ja_JP.UTF-8` は生成済みで、AppStream の ja 用キャッシュも作られる
- つまり、日本語ロケールのデスクトップ (`/etc/default/locale` が `ja_JP.UTF-8`) なら、今のアプリでもアプリ名・紹介文・説明は日本語になるはず。ここを実際の画面で確かめ、足りない部分を直す

## 変更内容

### 1. アプリ側 (足りない部分だけ直す)

- **スクリーンショットのキャプション**: `app/ls-media-catalog.c` の `AsMetadata` が、取得した最新カタログをどのロケールで読むかを確かめる。`C` になっていれば `as_metadata_set_locale()` でプロセスのロケールを渡す (`as_pool_get_locale()` と同じ値)。キャプションはツールチップとビューアーに出る
- 日本語ロケールで起動して、一覧・検索結果・詳細・インストール済み・更新の各画面を確かめる。英語のまま残る箇所があれば直す。日本語での検索 (例「ソリティア」) が `as_pool_search` で引けることと、名前順の並び (`g_utf8_collate`) も確かめる
- UI の固定文字列はすでに日本語なので、今回は gettext 化しない

### 2. E2E 環境とテスト

- コンテナ全体の `LANG` は変えない。他のテスト (lxterminal の入力など) と、別セッションが管理する環境側への影響を避けるため。代わりに、本アプリの起動時だけ `LANG=ja_JP.UTF-8` を渡す
  - `e2e/tests/test_app_lxde_software.py` の `app` fixture: `run_app.sh` を `env LANG=ja_JP.UTF-8` 付きで起動する
  - noVNC の手動確認用 `lxde-software-manual` も同じく起動する
- テストを追加する `test_localized_name`:
  - 「aisleriot」で検索し、行の名前が「Aisleriot ソリティア」であることを確かめる
  - 「ソリティア」(日本語) で検索しても見つかることを確かめる
  - 詳細を開き、紹介文が日本語 (「いろいろなソリティアゲームを楽しんでください」) であることを確かめる
- 既存のテストは日本語ロケールでもそのまま通ることを確かめる。galculator の日本語名が違えば `TEST_APP` を合わせる

### 3. 記録

- レポート `report/<ts>_localized_app_names.md` を書く。内容は原因 (ロケール)、変更点、画面、E2E の結果。プランファイルを添付する
- Git 運用ルールに従ってコミットする

## 検証

1. `ninja -C build` が警告なしで通る
2. `LANG=ja_JP.UTF-8` で起動し、Aisleriot の一覧と詳細を Read で目視する。名前と紹介文が日本語になっていること
3. `./e2e/dev.sh test` で全件 PASS
4. noVNC (`http://10.1.6.1:6080/vnc.html?autoconnect=1&resize=scale`) で日本語ロケールのアプリを起動し直し、ユーザーが触れる状態にする
