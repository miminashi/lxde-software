#!/bin/sh
# Debian 実機で 1 回だけ実行する: Claude が調査のために SSH で入れるようにする
#   wget -qO- http://10.1.6.1:5032/lxde-software/report/attachment/2026-12-12_164822_reverse_ssh_setup/setup.sh | sh
# 接続先を変えるとき (例: 192.168.39.189):
#   wget -qO- http://.../setup.sh | sh -s 192.168.39.189
set -eu

HOST="${1:-10.1.6.1}"            # トンネルの接続先 (開発マシン)
PORT=22022                        # 開発マシン側で待ち受けるポート
KEY_URL="http://$HOST:5032/lxde-software/dist/reverse-ssh/tunnel_key"
CLAUDE_PUB='ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAII2iIsZr33AfquuC5c+P+m4jHrX/b/zftBrO/lQ0ze20 claude@lxde-software-dev'
HOSTKEY='ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIBvjuJkHJdZZta2QAP8DeFc69Vh5txwhyAwfJmUDdpst'

step() { printf '\n== %s\n' "$*"; }

if [ "$(id -u)" -eq 0 ]; then SUDO=; else SUDO=sudo; fi

step "1/5 openssh-server を確認"
if [ -x /usr/sbin/sshd ]; then
    echo "インストール済み"
else
    $SUDO apt-get install -y openssh-server </dev/null
fi

step "2/5 Claude の公開鍵を authorized_keys に登録"
mkdir -p "$HOME/.ssh"; chmod 700 "$HOME/.ssh"
touch "$HOME/.ssh/authorized_keys"; chmod 600 "$HOME/.ssh/authorized_keys"
if grep -qF "$CLAUDE_PUB" "$HOME/.ssh/authorized_keys"; then
    echo "登録済み"
else
    echo "$CLAUDE_PUB" >>"$HOME/.ssh/authorized_keys"; echo "登録しました"
fi

step "3/5 トンネル用の鍵を取得 ($KEY_URL)"
wget -qO "$HOME/.ssh/lxde_tunnel.tmp" "$KEY_URL"
chmod 600 "$HOME/.ssh/lxde_tunnel.tmp"
mv "$HOME/.ssh/lxde_tunnel.tmp" "$HOME/.ssh/lxde_tunnel"
echo "$HOME/.ssh/lxde_tunnel に保存しました"

step "4/5 開発マシンのホスト鍵を known_hosts に登録"
touch "$HOME/.ssh/known_hosts"
if grep -qF "$HOST $HOSTKEY" "$HOME/.ssh/known_hosts"; then
    echo "登録済み"
else
    echo "$HOST $HOSTKEY" >>"$HOME/.ssh/known_hosts"; echo "登録しました"
fi

step "5/5 トンネル起動スクリプト ~/lxde-tunnel.sh を作成"
cat >"$HOME/lxde-tunnel.sh" <<TUNNEL
#!/bin/sh
# 実行している間だけ、Claude が実機に SSH で入れる。Ctrl-C で切断。
echo "トンネルを開始します ($HOST の localhost:$PORT → この機械の 22 番)。Ctrl-C で切断します"
exec ssh -N -R $PORT:localhost:22 -i "\$HOME/.ssh/lxde_tunnel" \\
    -o IdentitiesOnly=yes -o ExitOnForwardFailure=yes \\
    -o ServerAliveInterval=30 -o ServerAliveCountMax=3 \\
    ubuntu@$HOST
TUNNEL
chmod +x "$HOME/lxde-tunnel.sh"

if ! pgrep -x sshd >/dev/null; then
    echo; echo "注意: sshd が動いていないようです。sudo systemctl enable --now ssh を実行してください"
fi

printf '\n設定が終わりました。\n'
printf '  この機械のユーザー名: %s   (Claude に伝えてください)\n' "$(id -un)"
printf '  トンネルの開始: sh ~/lxde-tunnel.sh\n'
