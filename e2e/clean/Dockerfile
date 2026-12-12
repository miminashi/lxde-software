# 素の Debian (インストーラーで LXDE デスクトップを選んだ状態) を再現する E2E 環境
#   ビルドと実行は e2e/clean/run.sh から行う (ビルドコンテキストは e2e/)
#
# e2e/Dockerfile (開発用) との違い:
# - task-lxde-desktop を Recommends つきで入れる (実機と同じパッケージ構成)
# - packagekit・appstream・apt-config-icons は入れない (lxde-software の deb で初めて入る)
# - apt のソースはインストーラーが書く形 (main non-free-firmware、deb-src、security、updates)
# 実機と違って残る点: systemd / logind がない (lxpolkit は無効、polkit は E2E 用ルールで許可)
FROM debian:trixie

ENV DEBIAN_FRONTEND=noninteractive
ARG PKGSYSTEM_ENABLE_FSYNC=0

# インストーラーが書く sources.list (trixie)
RUN rm -f /etc/apt/sources.list.d/debian.sources \
    && printf '%s\n' \
      'deb http://deb.debian.org/debian/ trixie main non-free-firmware' \
      'deb-src http://deb.debian.org/debian/ trixie main non-free-firmware' \
      '' \
      'deb http://security.debian.org/debian-security trixie-security main non-free-firmware' \
      'deb-src http://security.debian.org/debian-security trixie-security main non-free-firmware' \
      '' \
      'deb http://deb.debian.org/debian/ trixie-updates main non-free-firmware' \
      'deb-src http://deb.debian.org/debian/ trixie-updates main non-free-firmware' \
      > /etc/apt/sources.list

# 1. デスクトップ (tasksel の「LXDE」と同じ。Recommends も入れる)
RUN apt-get update && apt-get install -y --no-install-recommends eatmydata \
    && eatmydata apt-get install -y task-lxde-desktop

# 2. テスト用 (表示・VNC・AT-SPI・操作・日本語)
RUN eatmydata apt-get install -y --no-install-recommends \
      xvfb x11-utils x11-xserver-utils x11vnc novnc websockify dbus-x11 \
      at-spi2-core python3-pyatspi gir1.2-atspi-2.0 python3-gi gir1.2-gtk-3.0 python3-pytest \
      xdotool wmctrl imagemagick locales fonts-noto-cjk sudo procps psmisc \
    && sed -i 's/^# *\(ja_JP.UTF-8\)/\1/; s/^# *\(en_US.UTF-8\)/\1/' /etc/locale.gen \
    && locale-gen

# lxde-software が入れるはずのものが、まだ入っていないことを確かめる
RUN for p in packagekit appstream apt-config-icons apt-config-icons-large; do \
      if dpkg-query -W -f='${db:Status-Abbrev}' "$p" 2>/dev/null | grep -q '^ii'; then \
        echo "unexpected: $p is installed" >&2; exit 1; fi; done; \
    ls /var/lib/apt/lists/ | grep -i dep11 && { echo "unexpected: DEP-11 lists" >&2; exit 1; }; true

ARG UID=1000
ARG GID=1000
RUN groupadd -g ${GID} dev \
    && useradd -m -u ${UID} -g ${GID} -G sudo -s /bin/bash dev \
    && echo 'dev ALL=(ALL) NOPASSWD:ALL' > /etc/sudoers.d/dev \
    && mkdir -p /run/user/${UID} && chown dev:dev /run/user/${UID} && chmod 700 /run/user/${UID} \
    && mkdir -p /run/dbus

# polkit: logind がないので allow_active が効かない。実機の「ログイン中のユーザー」の代わりに許可する
COPY polkit/ /etc/polkit-1/rules.d/
COPY start.sh /opt/e2e/start.sh
COPY tools/ /opt/e2e/tools/
COPY lib/ /opt/e2e/lib/
RUN chmod +x /opt/e2e/start.sh /opt/e2e/tools/* \
    && chmod 644 /etc/polkit-1/rules.d/*.rules \
    && ln -sf /bin/true /usr/bin/lxpolkit

# PATH には実機の一般ユーザー (/etc/profile) と同じく /usr/games を入れる。GIO は desktop ファイルの
# Exec を PATH で探し、見つからないと無効とみなす (メニューからゲームを起動できなくなる)
ENV DISPLAY=:1 \
    XDG_RUNTIME_DIR=/run/user/${UID} \
    DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/${UID}/bus \
    LANG=ja_JP.UTF-8 \
    PATH=/work/e2e/tools:/opt/e2e/tools:${PATH}:/usr/local/games:/usr/games \
    PYTHONPATH=/work/e2e/lib:/opt/e2e/lib \
    ARTIFACTS=/work/e2e/artifacts/clean \
    SCREEN_GEOMETRY=1280x800x24

USER dev
WORKDIR /work
CMD ["/opt/e2e/start.sh"]
