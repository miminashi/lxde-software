"""deb を入れた後、アプリを起動する前に利用者が sudo apt update を実行した場合 (旧 README の手順)。"""
from conftest import APT, apt_install, assert_icons_cached, deb_path, sh, swcatalog_state, wait_ready


def test_manual_apt_update(launch):
    apt_install(deb_path())
    r = sh(*APT, "update")
    assert r.returncode == 0, r.stderr
    state = swcatalog_state()
    assert state["yaml"] > 0 and state["icons"], state

    app = launch()
    wait_ready(app)
    assert_icons_cached(app)
