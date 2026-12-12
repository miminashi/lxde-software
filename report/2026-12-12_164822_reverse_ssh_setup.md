# Debian 実機へのリバース SSH 接続の設定手順

- **実施日時**: 2026年12月12日 16:48 (JST)

## 添付ファイル

- [実装プラン](attachment/2026-12-12_164822_reverse_ssh_setup/plan.md)
- [実機用の設定スクリプト setup.sh](attachment/2026-12-12_164822_reverse_ssh_setup/setup.sh)

## 前提・目的

- **背景**
  - Debian の実機に lxde-software を入れると、アプリのアイコンが歯車（アイコンなしの表示）になってしまう。
  - E2E 環境（Docker コンテナ）では、この現象を再現できていない。
- **目的**: Claude が実機に SSH で入り、直接調べられるようにする。
- **前提**
  - 実機は NAT の内側にある。実機から開発マシンへは届くが、開発マシンから実機へは届かない。そこで、実機から**リバース SSH トンネル**を張る。
  - 実機と作業者の手元の端末とのあいだでは、コピペができない。
    - 実機のブラウザでは、このレポートを見られる（`http://10.1.6.1:5032/lxde-software/report/`）。
    - このため、実機で手入力するのは短いコマンドだけにした。公開鍵などの長い文字列は、スクリプトに入れて `wget` で取り込む。
  - 開発マシンでは sudo を使えない。そのため sshd の設定は変えず、`ubuntu` ユーザーの `authorized_keys` だけで制限をかけている。

## 仕組み

```
実機 ──(ssh -R 22022:localhost:22)──▶ 開発マシン 10.1.6.1:22 (ubuntu)
                                          │
Claude: ssh <ユーザー名>@lxde-real ──▶ localhost:22022 ──(トンネル)──▶ 実機の sshd
```

- トンネルが張られている間だけ、開発マシンの `localhost:22022` が実機の SSH につながります。
- 実機でトンネルのコマンドを止める（Ctrl-C）と、Claude は実機に入れなくなります。常時接続にはしていません。

## 実機で行う手順

### 1. 設定スクリプトを実行する（初回のみ）

実機で、調査に使うユーザー（普段ログインしているユーザー）の端末を開き、次の 1 行を入力します。途中で sudo のパスワードを聞かれることがあります（openssh-server を入れるため）。

```sh
wget -qO- http://10.1.6.1:5032/lxde-software/report/attachment/2026-12-12_164822_reverse_ssh_setup/setup.sh | sh
```

実機から `10.1.6.1` に届かず、`192.168.39.189` には届く場合は、次のように入力します。

```sh
wget -qO- http://192.168.39.189:5032/lxde-software/report/attachment/2026-12-12_164822_reverse_ssh_setup/setup.sh | sh -s 192.168.39.189
```

スクリプトは次の 5 つを行います。

1. `openssh-server` がなければ入れる（sudo を使う）
2. Claude がログインに使う公開鍵を `~/.ssh/authorized_keys` に追加する
3. トンネル用の鍵を開発マシンから取得し、`~/.ssh/lxde_tunnel` に保存する
4. 開発マシンのホスト鍵を `~/.ssh/known_hosts` に登録する（初回接続の yes/no 確認をなくし、なりすましを防ぐため）
5. トンネルを張るスクリプト `~/lxde-tunnel.sh` を作る

最後に、次のように表示されます。

```
設定が終わりました。
  この機械のユーザー名: xxxx   (Claude に伝えてください)
  トンネルの開始: sh ~/lxde-tunnel.sh
```

**表示されたユーザー名を Claude に伝えてください。**

「注意: sshd が動いていないようです」と出た場合は、次を実行してください。

```sh
sudo systemctl enable --now ssh
```

### 2. 調査してほしいときにトンネルを張る

```sh
sh ~/lxde-tunnel.sh
```

- 「トンネルを開始します…」と表示されたまま止まっていれば、つながっています。この状態で Claude に「トンネルを張った」と伝えてください。
- 調査が終わったら Ctrl-C で切断します。端末を閉じても切断されます。
- 「remote port forwarding failed」と出て終わる場合は、前回のトンネルが開発マシン側にまだ残っています。1 分ほど待ってから、もう一度実行してください。

### 3. （任意）調査の間だけ sudo をパスワードなしにする

Claude の SSH 接続では、sudo のパスワードを入力できません。次のような root 権限が要る調査をさせる場合だけ、設定してください。

- パッケージの入れ直し
- `/var/lib/swcatalog` を消して、現象を再現し直す

```sh
echo "$USER ALL=(ALL) NOPASSWD:ALL" | sudo tee /etc/sudoers.d/90-lxde-debug
```

調査が終わったら、必ず消してください。

```sh
sudo rm /etc/sudoers.d/90-lxde-debug
```

設定しない場合、Claude は読み取りだけの調査を行います。root の作業が必要になったら、実行してほしいコマンドを伝えます。

## 開発マシン側で行ったこと

| 項目 | 内容 |
|---|---|
| Claude のログイン用の鍵 | `~/.ssh/lxde_realmachine`（ed25519、パスフレーズなし）。公開鍵は setup.sh に埋め込んである |
| 接続設定 | `~/.ssh/config` に `Host lxde-real` を追加（`localhost:22022`、`HostKeyAlias lxde-real`） |
| トンネル用の鍵 | `~/.ssh/lxde_tunnel_client`（ed25519）。配布用に `dist/reverse-ssh/tunnel_key` にコピーした（`dist/` は .gitignore の対象なのでコミットされない） |
| トンネル用の鍵の制限 | `~/.ssh/authorized_keys` に、次の制限をつけて登録した |

```
restrict,port-forwarding,permitlisten="localhost:22022",permitopen="127.0.0.1:1",command="/bin/false" ssh-ed25519 ... lxde-real-tunnel
```

- `restrict` で、シェル・pty・X11/エージェント転送・`~/.ssh/rc` をすべて無効にしています。
- `port-forwarding` と `permitlisten` で、開発マシンの `localhost:22022` で待ち受けるリバース転送だけを許可しています。
- `permitopen="127.0.0.1:1"` で、`-L` によるローカル転送の行き先を、どこにもつながらない場所に限定しています。開発マシンを踏み台にして、LAN 内のほかのホストへ接続することはできません。
  - `permitopen="none"` は authorized_keys では書式エラーになり、鍵ごと無効になったので使えませんでした。

## 検証

使い捨てのコンテナ（`debian:trixie`、sudo を許可した一般ユーザー `tester`）を実機の代わりにして、確かめました。

| 確認項目 | 結果 |
|---|---|
| `wget -qO- .../setup.sh \| sh` で openssh-server の導入、鍵・known_hosts の配置、`~/lxde-tunnel.sh` の作成ができる | OK |
| `sh ~/lxde-tunnel.sh` で、ホスト鍵の確認なしにトンネルがつながる | OK（開発マシンの `127.0.0.1:22022` / `[::1]:22022` で待ち受け） |
| 開発マシンから `ssh tester@lxde-real` でコンテナに入れる | OK |
| トンネル用の鍵でコマンドを実行する（`ssh ... id`） | 拒否（`/bin/false` で終了、rc=1） |
| トンネル用の鍵で別のポートにリバース転送する（`-R 22023:...`） | 拒否（`remote port forwarding failed`） |
| トンネル用の鍵でローカル転送する（`-L 22099:localhost:22`） | `permitopen` を足す前は通っていた。足した後は拒否 |
| 制限を変えた後も、本来のトンネルとログインが動く | OK |

検証の後、テスト用のコンテナと、テストで登録した `lxde-real` のホスト鍵（known_hosts）は消しました。実機への初回接続では、`StrictHostKeyChecking=accept-new` で実機のホスト鍵を登録します。

## 調査を終えたときの片付け

- **実機側**
  - `~/.ssh/authorized_keys` から `claude@lxde-software-dev` の行を消す
  - `~/.ssh/lxde_tunnel`、`~/lxde-tunnel.sh` を消す
  - 手順 3 を行った場合は、`/etc/sudoers.d/90-lxde-debug` を消す
  - SSH サーバーが不要なら、`sudo apt purge openssh-server` で消す
- **開発マシン側**（Claude が行う）
  - 実機の設定が終わったら、配布用の `dist/reverse-ssh/tunnel_key` を消す
  - 調査を終えるとき、`~/.ssh/authorized_keys` の `lxde-real-tunnel` の行と、`~/.ssh/lxde_*` の鍵、`~/.ssh/config` の `lxde-real` を消す

## 環境情報

- **開発マシン**
  - Ubuntu、OpenSSH 9.6p1
  - IP アドレスは `10.1.6.1`（ens19）と `192.168.39.189`（ens18）
  - sshd は 22 番で動作。sudo は使えない
- **レポートの配信**: `http://10.1.6.1:5032/`。`.md` は HTML で表示され、それ以外のファイルは生のまま返る
- **実機**: Debian 13 (trixie) + LXDE。詳しい構成は、接続後に調べてから記録する

## 再現方法（開発マシン側の準備）

```bash
# Claude のログイン用の鍵と接続設定
ssh-keygen -t ed25519 -N '' -C claude@lxde-software-dev -f ~/.ssh/lxde_realmachine
cat >>~/.ssh/config <<'EOF'
Host lxde-real
  HostName localhost
  Port 22022
  IdentityFile ~/.ssh/lxde_realmachine
  IdentitiesOnly yes
  HostKeyAlias lxde-real
  ServerAliveInterval 15
  ServerAliveCountMax 3
EOF

# トンネル用の鍵 (転送だけを許可する)
ssh-keygen -t ed25519 -N '' -C lxde-real-tunnel -f ~/.ssh/lxde_tunnel_client
echo "restrict,port-forwarding,permitlisten=\"localhost:22022\",permitopen=\"127.0.0.1:1\",command=\"/bin/false\" $(cat ~/.ssh/lxde_tunnel_client.pub)" >>~/.ssh/authorized_keys
mkdir -p dist/reverse-ssh && cp ~/.ssh/lxde_tunnel_client dist/reverse-ssh/tunnel_key && chmod 644 dist/reverse-ssh/tunnel_key

# 接続 (実機でトンネルが張られた後)
ssh -o StrictHostKeyChecking=accept-new <実機のユーザー名>@lxde-real
```

## 参照した過去のレポート

- [インストール直後でも一覧とアイコンが出るようにする](2026-12-12_143551_catalog_bootstrap.md)（今回の調査のきっかけになった、アイコンが歯車になる問題の対策）
- [Debian 向け deb パッケージの作成レポート](2026-12-12_125441_debian_package.md)
