# lxde-software

LXDE で使える、軽量なソフトウェアセンターです。GNOME Software の代わりに使えます。

- カテゴリやキーワードでアプリを探せます。
- スクリーンショットを見て、アプリをインストール・削除・更新できます。
- アプリの情報は AppStream から、パッケージの操作は PackageKit を通して行います。
- Debian stable (trixie) を主な対象にしています。

## インストール (Debian trixie)

### 1. deb パッケージを作る

Docker が使えるマシンで実行します。

```bash
git clone https://github.com/miminashi/lxde-software.git
cd lxde-software
packaging/build-deb.sh
```

`dist/lxde-software_0.1.0_amd64.deb` ができます。初回はビルド環境のイメージを作るので、数分かかります。

### 2. インストールする

deb を Debian のマシンにコピーして、次のコマンドを実行します。

```bash
sudo apt update
sudo apt install ./lxde-software_0.1.0_amd64.deb
sudo apt update
```

- ファイル名の前の `./` が必要です。付けないと、apt がリポジトリからパッケージを探して失敗します。
- 依存パッケージも自動で入ります。必須なのは PackageKit と AppStream です。推奨としてアイコンのデータ (`apt-config-icons`) と認証エージェントも入ります。
- 最後にもう一度 `apt update` を実行するのは、アイコンのデータを取得するためです。`apt-config-icons` は、入れた後の `apt update` から有効になります。
- `--no-install-recommends` は付けないでください。アイコンのデータが入らず、アイコンが汎用のものになります。

### 3. 起動する

LXDE のメニューの「システムツール」にある「ソフトウェア」から起動します。端末からなら `lxde-software` でも起動できます。インストールなどの操作のときは、パスワードの入力を求められます。

### アンインストール

```bash
sudo apt remove lxde-software
```

## ネットワークの利用について

Debian のアプリのスクリーンショットを表示するため、アプリは配布元の最新カタログ (https://appstream.debian.org、約 8MB) を取得します。取得したカタログは `~/.cache/lxde-software/` に保存し、更新を確かめるのは週 1 回までです。apt が取得するミラーのカタログは、スクリーンショットの URL が古くなっていることがあるためです。

## 開発

ソースからビルドします。

```bash
sudo apt install meson pkgconf libgtk-3-dev libappstream-dev libpackagekit-glib2-dev libsoup-3.0-dev
meson setup build
ninja -C build
./build/app/lxde-software
```

E2E テスト環境 (Docker 上の LXDE デスクトップ) については、[e2e/README.md](e2e/README.md) を参照してください。

## ライセンス

GPL-2.0-or-later
