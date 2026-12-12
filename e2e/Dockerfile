# LXDE デスクトップ E2E テスト環境 (Xvfb + LXDE + AT-SPI + PackageKit + noVNC)
FROM debian:trixie

ENV DEBIAN_FRONTEND=noninteractive
# ビルド中だけ fsync を止める (HDD では dpkg / update-mime-database の fsync が支配的)。
# ARG なので実行時の環境変数には残らない。apt-get install は eatmydata 経由で実行する。
ARG PKGSYSTEM_ENABLE_FSYNC=0

# --- パッケージ -----------------------------------------------------------
# 変更の少ない順にレイヤーを分けている。パッケージを足すときは、まず末尾の
# 「追加パッケージ」レイヤーに書く (上のレイヤーを変えると以降が全部再実行になる)。

# 1. デスクトップ・表示まわり
RUN apt-get update && apt-get install -y --no-install-recommends eatmydata \
    && eatmydata apt-get install -y --no-install-recommends \
      # 仮想ディスプレイ / VNC / noVNC
      xvfb x11-utils x11-xserver-utils x11vnc novnc websockify \
      # デスクトップ
      lxde-core lxterminal openbox dbus dbus-x11 dbus-user-session \
      # アイコンテーマ (パネル・アプリアイコン表示用)
      lxde-icon-theme adwaita-icon-theme hicolor-icon-theme librsvg2-common \
      # アクセシビリティ (AT-SPI)
      at-spi2-core python3-pyatspi gir1.2-atspi-2.0 \
      # 操作・スクリーンショット
      xdotool wmctrl imagemagick \
      # Python / テスト
      python3 python3-gi gir1.2-gtk-3.0 python3-pytest \
      # 日本語表示・ロケール
      fonts-noto-cjk fonts-dejavu-core locales \
      # その他
      sudo ca-certificates less vim-tiny procps psmisc \
    && sed -i 's/^# *\(ja_JP.UTF-8\)/\1/; s/^# *\(en_US.UTF-8\)/\1/' /etc/locale.gen \
    && locale-gen

# 2. ビルド (GTK3 + AppStream + PackageKit) とデバッグ
RUN eatmydata apt-get install -y --no-install-recommends \
      build-essential pkg-config meson ninja-build git \
      libgtk-3-dev libappstream-dev libpackagekit-glib2-dev libsoup-3.0-dev \
      gdb strace valgrind

# 3. パッケージ管理系 (開発対象アプリのバックエンド)
# appstream を入れてから apt update すると DEP-11 (AppStream カタログ) も取得される
RUN eatmydata apt-get install -y --no-install-recommends \
      packagekit packagekit-tools polkitd pkexec appstream \
      # DEP-11 のアイコン (48/64/128px) も apt update で取得する (gnome-software と同じ)
      apt-config-icons apt-config-icons-large \
      gir1.2-packagekitglib-1.0 gir1.2-appstream-1.0 \
    && apt-get update   # AppStream カタログ取得のため lists は残す

# 4. 追加パッケージ (新しく必要になったものはここに足す。溜まったら上へ統合する)
# RUN eatmydata apt-get install -y --no-install-recommends <pkg>

# --- ユーザー -------------------------------------------------------------
# ホストと UID/GID を合わせ、/work 上の生成物の所有者を一致させる
# (ARG を apt より後に置き、UID が違ってもパッケージのレイヤーはキャッシュを使えるようにする)
ARG UID=1000
ARG GID=1000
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
# PATH には実機の一般ユーザー (/etc/profile) と同じく /usr/games を入れる。GIO は desktop ファイルの
# Exec を PATH で探し、見つからないと無効とみなす (メニューからゲームを起動できなくなる)
ENV DISPLAY=:1 \
    XDG_RUNTIME_DIR=/run/user/${UID} \
    DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/${UID}/bus \
    LANG=C.UTF-8 \
    PATH=/work/e2e/tools:/opt/e2e/tools:${PATH}:/usr/local/games:/usr/games \
    PYTHONPATH=/work/e2e/lib:/opt/e2e/lib \
    ARTIFACTS=/work/e2e/artifacts \
    SCREEN_GEOMETRY=1280x800x24

USER dev
WORKDIR /work
EXPOSE 6080
CMD ["/opt/e2e/start.sh"]
