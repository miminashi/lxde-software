#!/bin/sh
# 素の Debian に初めて入れたときの状態を再現して、画面のセッション内でアプリを起動する
pkill -x lxde-software
sudo -n apt-get -y -q purge lxde-software appstream apt-config-icons apt-config-icons-large >/dev/null 2>&1; echo purge=$?
sudo -n rm -f /var/lib/apt/lists/*dep11*; sudo -n rm -rf /var/lib/swcatalog /var/cache/swcatalog; rm -rf ~/.cache/lxde-software
sudo -n pkill -x packagekitd; sleep 2
sudo -n apt-get install -y -q /tmp/ls-new.deb >/dev/null 2>&1; echo install=$?; sleep 2
echo packagekitd=$(pgrep packagekitd) dep11=$(ls /var/lib/apt/lists | grep -c dep11)
scope=$(cut -d: -f3 /proc/$(pgrep -x lxpanel)/cgroup)
DISPLAY=:0 nohup sh -c "echo \$\$ | sudo -n tee /sys/fs/cgroup$scope/cgroup.procs >/dev/null; exec env LS_DEBUG=1 lxde-software" > /tmp/ls-debug.log 2>&1 &
sleep 3; echo app_cgroup=$(cat /proc/$(pgrep -x lxde-software)/cgroup)
