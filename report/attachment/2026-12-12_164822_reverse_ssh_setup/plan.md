# 実機へのリバース SSH の手順書 (レポート) と設定スクリプトを用意する

## Context

Debian 実機でアイコンが歯車になる問題を調べるため、Claude が実機に SSH で入れるようにしたい。実機は NAT の内側にあり、実機からこのマシンへは届くが、逆は届かない。そこで実機からリバース SSH トンネルを張る。

実機とのあいだでコピペはできない。ただし実機のブラウザからはレポートを見られる。`http://10.1.6.1:5032/lxde-software/` がプロジェクトのディレクトリを配信していて、`.md` は HTML で、それ以外のファイルは生のまま返す (確認済み)。そこで次のようにする。
- 手順はレポートにまとめる
- 長い文字列 (公開鍵やトンネル用の鍵など) は、実機が `wget` で取得するスクリプトに入れる
- 実機で手入力するのは短いコマンドだけにする
- 実機の公開鍵をこちらへ返す手段もないので、トンネル用の鍵はこちらで作る。秘密鍵は git の管理外の場所に一時的に置いて配る

済んでいること:
- Claude が実機にログインするための鍵 `~/.ssh/lxde_realmachine` を作成済み
- `~/.ssh/config` に `Host lxde-real` (localhost:22022、HostKeyAlias lxde-real) を追加済み

制約:
- このマシンでは sudo が使えないので、sshd の設定は変えない。`ubuntu` の authorized_keys だけを使う

## 変更内容

### 1. トンネル用の鍵 (このマシン側)
- `ssh-keygen -t ed25519 -N '' -f ~/.ssh/lxde_tunnel_client` で鍵を作る
- 公開鍵を `~/.ssh/authorized_keys` に、次の制限つきで追加する
  - `restrict,port-forwarding,permitlisten="localhost:22022",command="/bin/false"`
  - シェルもコマンドも実行できず、localhost:22022 へのリバース転送だけを許可する。`~/.ssh/rc` も restrict で無効になる
- 秘密鍵を `dist/reverse-ssh/tunnel_key` にコピーする。`dist/` は .gitignore の対象なのでコミットされない。5032 からは配信される
- 実機の設定が終わったら、このコピーは削除する (レポートにも書く)

### 2. 実機用スクリプト (`report/attachment/<ts>_reverse_ssh_setup/` に置いて、コミットする)
- **`setup.sh`**: 初回に 1 回だけ実行する。`wget -qO- <URL> | sh` で動かす
  1. `openssh-server` がなければ `sudo apt-get install -y openssh-server` で入れる (root なら sudo なし)
  2. `~/.ssh/authorized_keys` に Claude の公開鍵 (`lxde_realmachine.pub`、スクリプトに埋め込む) を追加する。すでにあれば追加しない
  3. トンネル用の秘密鍵を `http://10.1.6.1:5032/lxde-software/dist/reverse-ssh/tunnel_key` から `~/.ssh/lxde_tunnel` に取得し、`chmod 600` する
  4. このマシンのホスト鍵 (`/etc/ssh/ssh_host_ed25519_key.pub` を埋め込む) を `~/.ssh/known_hosts` に `10.1.6.1` の鍵として登録する。yes/no の確認とホストのなりすましを防ぐため
  5. `~/lxde-tunnel.sh` を作る。中身は `ssh -N -R 22022:localhost:22 -i ~/.ssh/lxde_tunnel -o ExitOnForwardFailure=yes -o ServerAliveInterval=30 ubuntu@10.1.6.1`
  6. 最後に、実機のユーザー名と「`sh ~/lxde-tunnel.sh` でトンネルを開始」と表示する
- 調査中の sudo (任意): スクリプトには含めない。レポートに、短い手入力のコマンドとして載せる (`/etc/sudoers.d/90-lxde-debug` の作成と削除)
- 接続先アドレスは 10.1.6.1 を既定にする。届かないときに備えて 192.168.39.189 を使う手順もレポートに書く (スクリプトの先頭の `HOST=` を変えるか、引数で渡す)

### 3. レポート `report/<ts>_reverse_ssh_setup.md`
- タイトル: 「Debian 実機へのリバース SSH 接続の設定手順」
- 必須セクション: 日時 (JST)、前提・目的、環境情報、再現方法、参照した過去のレポート、添付ファイル (plan.md、setup.sh)
- 実機での手順: ブラウザでこのレポートを開いて、手で打つ前提で書く
  1. `wget -qO- http://10.1.6.1:5032/lxde-software/report/attachment/<ts>_reverse_ssh_setup/setup.sh | sh`
  2. 調査してほしいときに `sh ~/lxde-tunnel.sh` を実行し、Claude に伝える。Ctrl-C で切断する
  3. 任意で sudo を許可する。調査後に削除する
- こちら側で行ったこと: 鍵、config、authorized_keys の制限
- セキュリティと片付け
  - トンネル用の鍵でできることは、転送だけ
  - 配布用の秘密鍵は、設定が終わったら消す
  - 調査を終えるときに消すもの
    - 実機側: authorized_keys の Claude の鍵の行、`~/.ssh/lxde_tunnel`、`~/lxde-tunnel.sh`、sudoers
    - こちら側: authorized_keys の制限つきの行
- 実機のユーザー名は分からないので、接続時に `ssh <ユーザー名>@lxde-real` と指定する。ユーザー名は setup.sh の出力に出るので、Claude に伝えてもらう

### 4. コミット
- レポートと setup.sh、plan.md をコミットする (秘密鍵は含めない)。push はしない (レポートは 5032 で見られる)

## 検証
1. 使い捨てのコンテナ `docker run --rm -it debian:trixie` を「実機の代わり」にする。`apt-get install wget` だけを入れてから `wget -qO- <URL> | sh` を実行し、次を確かめる
   - openssh-server が入る
   - 鍵と known_hosts が置かれる
   - `~/lxde-tunnel.sh` ができる
2. コンテナの中で sshd を手で起動し、`sh ~/lxde-tunnel.sh` を実行する。確かめること:
   - ホスト鍵の確認プロンプトが出ずにトンネルがつながる
   - このマシンで `ssh root@lxde-real hostname` を実行すると、コンテナに入れる
3. トンネル用の鍵で、ポート転送以外ができないことを確かめる
   - `ssh -i tunnel_key ubuntu@10.1.6.1 id` が失敗する
   - 22022 以外のポートへの `-R` が拒否される
4. 後片付け: テスト用コンテナを消し、`ssh-keygen -R lxde-real` でテスト時のホスト鍵を消す
5. 5032 でレポートが表示され、setup.sh が生のまま取得できることを `curl` で確かめる
