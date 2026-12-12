"""インストール直後 (カタログとアイコンがまだない状態) でも、アプリが自分で取得して表示できる。

deb をインストールしただけでは、appstream・apt-config-icons が入った後の apt update が
まだなので、/var/lib/swcatalog にカタログもアイコンもない。アプリは起動時にそれを検出し、
PackageKit でキャッシュを更新する (appstream の apt フックが /var/lib/swcatalog へ展開する)。
"""
import glob
import os

import pytest

import e2e
from test_app_lxde_software import APP_LANG, APP_NAME, TEST_APP, TEST_PKG, app_bin, icon_source, sh, tab  # noqa: F401

STAMP = os.path.expanduser("~/.cache/lxde-software/catalog-refresh-stamp")


def catalog_present():
    return bool(glob.glob("/var/lib/swcatalog/yaml/*")) and bool(glob.glob("/var/lib/swcatalog/icons/*/"))


@pytest.fixture
def fresh_system():
    """カタログ・アイコン・AppStream のキャッシュを消して、インストール直後の状態にする。"""
    sh("stop_app.sh", APP_NAME)
    sh("bash", "-c", "sudo rm -f /var/lib/swcatalog/yaml/* /var/lib/apt/lists/*dep11* && "
                     "sudo rm -rf /var/lib/swcatalog/icons/* /var/cache/swcatalog/cache/* && "
                     "sudo appstreamcli refresh --force")
    sh("rm", "-rf", os.path.expanduser("~/.cache/appstream"), STAMP)
    assert not catalog_present()
    yield
    sh("stop_app.sh", APP_NAME)
    # 失敗したときに備えて、カタログを元に戻す
    if not catalog_present():
        sh("sudo", "apt-get", "-o", "DPkg::Lock::Timeout=120", "update")


def test_bootstrap_catalog_and_icons(fresh_system, app_bin):
    r = sh("env", f"LANG={APP_LANG}", "run_app.sh", "--name", APP_NAME, "--timeout", "60", app_bin)
    assert r.returncode == 0, r.stdout + r.stderr
    app = e2e.get_app(APP_NAME, timeout=30)

    # カタログがないので、アプリ情報の取得が始まる
    e2e.find(app, role="label", name="アプリ情報を取得しています…", showing=True, timeout=60)
    e2e.screenshot("ls-bootstrap-fetching")

    search = e2e.find(app, role="text", name="検索", timeout=30)
    assert e2e.wait_until(lambda: "sensitive" in e2e.states(search), 300), \
        "アプリ情報の取得が終わらない\n" + e2e.dump(app)
    assert catalog_present(), "/var/lib/swcatalog にカタログかアイコンがない"
    assert os.path.exists(STAMP), "取得を試した時刻が記録されていない"

    # 取得したカタログで検索でき、アイコンもキャッシュから表示される
    e2e.click(tab(app, "探す"))
    e2e.set_text(search, TEST_PKG)
    row = e2e.find(app, role="list item", name=TEST_APP, showing=True, timeout=30)
    assert e2e.wait_until(lambda: icon_source(row) == "cached", 10), \
        f"アイコンの取得元: {icon_source(row)!r}"
    e2e.screenshot("ls-bootstrap-done")
