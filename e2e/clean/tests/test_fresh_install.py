"""素の Debian に deb を入れて起動するだけで、一覧とアイコンが出る (README のインストール手順どおり)。"""
import e2e
from conftest import apt_install, assert_icons_cached, deb_path, pkg_installed, swcatalog_state, wait_ready


def test_fresh_install(launch):
    assert not pkg_installed("appstream")
    apt_install(deb_path())          # Recommends も入れる (apt の既定)
    for p in ("lxde-software", "appstream", "apt-config-icons", "packagekit"):
        assert pkg_installed(p), p
    before = swcatalog_state()
    assert before["yaml"] == 0, before   # まだ DEP-11 を取得していない

    app = launch()
    e2e.find(app, role="label", name="アプリ情報を取得しています…", showing=True, timeout=60)
    wait_ready(app)
    after = swcatalog_state()
    assert after["yaml"] > 0 and after["icons"], after
    assert_icons_cached(app)
