# lxde-software

[![CI](https://github.com/miminashi/lxde-software/actions/workflows/ci.yml/badge.svg)](https://github.com/miminashi/lxde-software/actions/workflows/ci.yml)

LXDE で使える、軽量なソフトウェアセンターです。GNOME Software の代わりに使えます。

- カテゴリやキーワードでアプリを探せます。
- スクリーンショットを見て、アプリをインストール・削除・更新できます。
- アプリの情報は AppStream から、パッケージの操作は PackageKit を通して行います。
- Debian stable (trixie) を主な対象にしています。

## スクリーンショット

| カテゴリ | カテゴリ内のアプリ一覧 |
|---|---|
| ![カテゴリ一覧](docs/screenshots/categories.png) | ![「ゲーム」カテゴリのアプリ一覧](docs/screenshots/category-games.png) |

アプリの詳細 (スクリーンショット・説明・インストール):

![galculator の詳細ページ](docs/screenshots/details.png)

## インストール (Debian trixie)

### 1. deb パッケージをダウンロードする

[Releases](https://github.com/miminashi/lxde-software/releases/latest) から `lxde-software_<バージョン>_amd64.deb` をダウンロードします。端末からなら次のようにします。

```bash
wget https://github.com/miminashi/lxde-software/releases/download/v0.1.2/lxde-software_0.1.2_amd64.deb
```

自分でビルドしたいときは、下の「[ソースからビルドする](#ソースからビルドする)」を参照してください。

### 2. インストールする

ダウンロードしたディレクトリで、次のコマンドを実行します。

```bash
sudo apt update
sudo apt install ./lxde-software_0.1.2_amd64.deb
```

- ファイル名の前の `./` が必要です。付けないと、apt がリポジトリからパッケージを探して失敗します。
- 依存パッケージも自動で入ります。必須なのは PackageKit、AppStream、アイコンのデータを取得する設定 (`apt-config-icons`) です。推奨として、大きいアイコン (`apt-config-icons-large`) と認証エージェントも入ります。

### 3. 起動する

LXDE のメニューの「システムツール」にある「ソフトウェア」から起動します。端末からなら `lxde-software` でも起動できます。インストールなどの操作のときは、パスワードの入力を求められます。

インストールした直後は、アプリ情報 (AppStream のカタログ) とアイコンのデータがまだありません。初回の起動時に、アプリが自動で取得します (`apt update` と同じ処理です)。「アプリ情報を取得しています…」と表示されている間は、ネットワークの速さによっては数十秒かかります。取得に失敗したときは、次に起動したときに取得し直します。ただし、取得し直すのは 1 日 1 回までです。

### アンインストール

```bash
sudo apt remove lxde-software
```

### うまく動かないとき

アプリの一覧が出ない、アイコンが歯車 (汎用のアイコン) のまま、といったときは、端末から次のように起動すると診断の情報が出ます。

```bash
LS_DEBUG=1 lxde-software 2>&1 | grep -E 'swcatalog|icon:'
```

- `swcatalog:` の行に、アプリ情報とアイコンのディレクトリの中身、apt の設定でアイコンの取得が有効になっているか (`DEP-11-icons...::DefaultEnabled`)、アイコンが見つからないアプリの数と理由が出ます。
- `icon:` の行に、アプリごとにどのアイコンを使ったか (または使えなかった理由) が出ます。
- 自動での取得は 1 日 1 回までです。すぐにやり直したいときは、`~/.cache/lxde-software/catalog-refresh-stamp` を消してから起動するか、`sudo apt update` を実行してください。

## ネットワークの利用について

Debian のアプリのスクリーンショットを表示するため、アプリは配布元の最新カタログ (https://appstream.debian.org、約 8MB) を取得します。取得したカタログは `~/.cache/lxde-software/` に保存し、更新を確かめるのは週 1 回までです。apt が取得するミラーのカタログは、スクリーンショットの URL が古くなっていることがあるためです。

## ソースからビルドする

deb パッケージを作るときは、Docker が使えるマシンで実行します。

```bash
git clone https://github.com/miminashi/lxde-software.git
cd lxde-software
packaging/build-deb.sh
```

`dist/lxde-software_0.1.2_amd64.deb` ができます。初回はビルド環境のイメージを作るので、数分かかります。lintian で error か warning が出たときや、desktop ファイル・metainfo の検証に通らないときは失敗します。

## 開発

ソースからビルドして、そのまま動かします。

```bash
sudo apt install meson pkgconf libgtk-3-dev libappstream-dev libpackagekit-glib2-dev libsoup-3.0-dev
meson setup build
ninja -C build
./build/app/lxde-software
```

E2E テスト環境 (Docker 上の LXDE デスクトップ) については、[e2e/README.md](e2e/README.md) を参照してください。

### CI

GitHub Actions ([.github/workflows/ci.yml](.github/workflows/ci.yml)) で、main への push と pull request ごとに次を行います。

- バージョンの整合 (`packaging/check-version.sh`)
- deb のビルド・lintian・メタデータの検証 (`packaging/build-deb.sh`)
- 素の Debian に deb を入れるところからの E2E (`e2e/clean/run.sh`)。スクリーンショットとログは、実行結果の artifact `e2e-clean-artifacts` に入ります

### リリースの手順

1. 次の 3 か所のバージョンを上げます。
   - `meson.build` の `version`
   - `debian/changelog` に新しいエントリを足す (`dch -v <バージョン>`)
   - `data/io.github.miminashi.LxdeSoftware.metainfo.xml` の `<releases>` の先頭に `<release version="..." date="..."/>` を足す
2. `packaging/check-version.sh` で、3 か所がそろっていることを確かめます。
3. コミットして main に push し、CI が通ったらタグを push します。
   ```bash
   git tag v<バージョン>
   git push origin v<バージョン>
   ```
4. [.github/workflows/release.yml](.github/workflows/release.yml) が、CI (ビルドと E2E) を通してから Release を作り、deb と `SHA256SUMS` を添付します。リリースノートには `debian/changelog` の先頭のエントリが入ります。

## ライセンス

GPL-2.0-or-later
