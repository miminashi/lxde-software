# LXDE デスクトップ E2E テスト環境 (Xvfb + LXDE + AT-SPI + PackageKit + noVNC)
FROM debian:trixie

ARG UID=1000
ARG GID=1000
ENV DEBIAN_FRONTEND=noninteractive

# --- パッケージ -----------------------------------------------------------
# appstream を先に入れてから apt update すると DEP-11 (AppStream カタログ) も取得される
RUN apt-get update && apt-get install -y --no-install-recommends \
      # 仮想ディスプレイ / VNC / noVNC
      xvfb x11-utils x11-xserver-utils x11vnc novnc websockify \
      # デスクトップ
      lxde-core lxterminal openbox dbus dbus-x11 dbus-user-session \
      # アクセシビリティ (AT-SPI)
      at-spi2-core python3-pyatspi gir1.2-atspi-2.0 \
      # 操作・スクリーンショット
      xdotool wmctrl imagemagick \
      # デバッグ
      gdb strace valgrind procps psmisc \
      # パッケージ管理系 (開発対象アプリのバックエンド)
      packagekit packagekit-tools polkitd pkexec appstream \
      # DEP-11 のアイコン (48/64/128px) も apt update で取得する (gnome-software と同じ)
      apt-config-icons apt-config-icons-large \
      gir1.2-packagekitglib-1.0 gir1.2-appstream-1.0 \
      # ビルド (GTK3 + AppStream + PackageKit)
      build-essential pkg-config meson ninja-build git \
      libgtk-3-dev libappstream-dev libpackagekit-glib2-dev libsoup-3.0-dev \
      # Python / テスト
      python3 python3-gi gir1.2-gtk-3.0 python3-pytest \
      # 日本語表示・ロケール
      fonts-noto-cjk fonts-dejavu-core locales \
      # その他
      sudo ca-certificates less vim-tiny \
    && sed -i 's/^# *\(ja_JP.UTF-8\)/\1/; s/^# *\(en_US.UTF-8\)/\1/' /etc/locale.gen \
    && locale-gen \
    && apt-get update   # AppStream カタログ取得のため lists は残す

# アイコンテーマ (パネル・アプリアイコン表示用)
RUN apt-get install -y --no-install-recommends \
      lxde-icon-theme adwaita-icon-theme hicolor-icon-theme librsvg2-common

# --- ユーザー -------------------------------------------------------------
# ホストと UID/GID を合わせ、/work 上の生成物の所有者を一致させる
RUN groupadd -g ${GID} dev \
    && useradd -m -u ${UID} -g ${GID} -s /bin/bash dev \
    && echo 'dev ALL=(ALL) NOPASSWD:ALL' > /etc/sudoers.d/dev \
    && mkdir -p /run/user/${UID} && chown dev:dev /run/user/${UID} && chmod 700 /run/user/${UID} \
    && mkdir -p /run/dbus

# PackageKit を dev ユーザーがパスワードなしで使えるようにする (E2E でインストールを試すため)
COPY polkit/ /etc/polkit-1/rules.d/
COPY start.sh /opt/e2e/start.sh
COPY tools/ /opt/e2e/tools/
COPY lib/ /opt/e2e/lib/
RUN chmod +x /opt/e2e/start.sh /opt/e2e/tools/* \
    && chmod 644 /etc/polkit-1/rules.d/*.rules \
    # lxpolkit は logind がないと "No session for pid" ダイアログを出すため無効化
    # (認可は polkit ルールで行う。lxsession が組み込み設定で起動するので置き換える)
    && ln -sf /bin/true /usr/bin/lxpolkit

# docker exec でも同じセッションに接続できるよう、アドレスを固定して ENV で渡す
# tools/lib はマウントされた /work/e2e 側を優先 (編集が再ビルドなしで反映される)
ENV DISPLAY=:1 \
    XDG_RUNTIME_DIR=/run/user/${UID} \
    DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/${UID}/bus \
    LANG=C.UTF-8 \
    PATH=/work/e2e/tools:/opt/e2e/tools:${PATH} \
    PYTHONPATH=/work/e2e/lib:/opt/e2e/lib \
    ARTIFACTS=/work/e2e/artifacts \
    SCREEN_GEOMETRY=1280x800x24

USER dev
WORKDIR /work
EXPOSE 6080
CMD ["/opt/e2e/start.sh"]
