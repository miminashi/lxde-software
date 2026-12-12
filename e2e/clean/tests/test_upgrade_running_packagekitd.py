"""旧版 (apt-config-icons なし) の状態から、packagekitd が動いたまま新しい deb に入れ替えた場合。

packagekitd は起動時に apt の設定を読み込むので、後から入った apt-config-icons
(/etc/apt/apt.conf.d/60icons) を知らないままキャッシュを更新し、アイコンを取得しない可能性がある。
"""
from conftest import apt_install, assert_icons_cached, deb_path, packagekitd_pid, sh, swcatalog_state, wait_ready


def test_upgrade_running_packagekitd(launch):
    # 旧版の状態: appstream と packagekit はあるが、apt-config-icons はない
    apt_install("--no-install-recommends", "appstream", "packagekit", "packagekit-tools")
    r = sh("pkcon", "-y", "refresh", "force")
    assert r.returncode == 0, r.stdout + r.stderr
    old = swcatalog_state()
    assert old["yaml"] > 0 and not old["icons"], old
    pid = packagekitd_pid()
    assert pid, "packagekitd が動いていない"

    # packagekitd が動いたまま、新しい deb を入れる (apt-config-icons が入る)
    apt_install(deb_path())
    print("packagekitd:", pid, "->", packagekitd_pid())

    app = launch()
    wait_ready(app)
    print("swcatalog:", swcatalog_state())
    assert_icons_cached(app)
