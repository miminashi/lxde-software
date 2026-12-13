"""素の Debian (e2e/clean/Dockerfile) で、deb を入れるところから試す E2E の共通処理。

各テストファイルは、e2e/clean/run.sh が新しいコンテナで 1 つずつ実行する (システムの状態を変えるため)。
"""
import glob
import os
import subprocess
import sys

import pytest

import e2e

sys.path.insert(0, "/work/e2e/tests")
from test_app_lxde_software import APP_LANG, APP_NAME, button, icon_source, sh, tab  # noqa: E402,F401

APP_BIN = "/usr/bin/lxde-software"
STAMP = os.path.expanduser("~/.cache/lxde-software/catalog-refresh-stamp")
APT = ("sudo", "apt-get", "-o", "DPkg::Lock::Timeout=120")


def deb_path():
    debs = sorted(glob.glob("/work/dist/lxde-software_*_amd64.deb"), key=os.path.getmtime)
    assert debs, "dist/ に deb がない (packaging/build-deb.sh で作る)"
    return debs[-1]


def apt_install(*args):
    r = sh(*APT, "install", "-y", *args)
    assert r.returncode == 0, r.stdout[-3000:] + r.stderr[-3000:]
    return r


def pkg_installed(name):
    r = sh("dpkg-query", "-W", "-f=${db:Status-Abbrev}", name)
    return r.returncode == 0 and r.stdout.startswith("ii")


def swcatalog_state():
    """/var/lib/swcatalog の yaml の数と、アイコンのサイズディレクトリごとの件数。"""
    yaml = glob.glob("/var/lib/swcatalog/yaml/*")
    icons = {d: len(os.listdir(d)) for d in glob.glob("/var/lib/swcatalog/icons/*/*") if os.access(d, os.R_OK)}
    return {"yaml": len(yaml), "icons": icons}


def packagekitd_pid():
    r = sh("pgrep", "-x", "packagekitd")
    return r.stdout.strip() or None


@pytest.fixture(scope="session", autouse=True)
def desktop_ready():
    subprocess.run(["desktop_ready.sh", "90"], check=True)


@pytest.fixture
def launch():
    """インストール済みの lxde-software を日本語ロケール・診断出力つきで起動する。"""
    def _launch():
        r = sh("env", f"LANG={APP_LANG}", "LS_DEBUG=1", "run_app.sh", "--name", APP_NAME,
               "--timeout", "60", APP_BIN)
        assert r.returncode == 0, r.stdout + r.stderr
        return e2e.get_app(APP_NAME, timeout=30)
    yield _launch
    sh("stop_app.sh", APP_NAME)


def wait_ready(app, timeout=600):
    search = e2e.find(app, role="text", name="検索", timeout=30)
    assert e2e.wait_until(lambda: "sensitive" in e2e.states(search), timeout), \
        "起動処理が終わらない\n" + e2e.dump(app)
    return search


def assert_icons_cached(app):
    """「ゲーム」カテゴリの一覧の先頭のアプリが、DEP-11 のアイコン (cached) で表示されている。"""
    e2e.click(tab(app, "探す"))
    e2e.click(button(app, "ゲーム"))
    e2e.find(app, role="label", name_re=r"^ゲーム \(\d+ 件\)$", showing=True, timeout=30)
    rows = e2e.wait_until(lambda: e2e.find_all(app, role="list item", showing=True) or None, 30)
    assert rows, "ゲームの一覧が空\n" + e2e.dump(app)
    rows = rows[:8]
    sources = [icon_source(r) for r in rows]
    e2e.screenshot("clean-games")
    assert sources.count("cached") >= len(sources) * 0.8, \
        f"アイコンの取得元: {sources}\nswcatalog: {swcatalog_state()}"


@pytest.hookimpl(hookwrapper=True)
def pytest_runtest_makereport(item, call):
    outcome = yield
    rep = outcome.get_result()
    if rep.when == "call" and rep.failed:
        rep.sections.append(("screenshot", e2e.screenshot(f"FAIL-clean-{item.name}")))
        log = os.path.join(os.environ.get("ARTIFACTS", "/tmp"), "logs", f"{APP_NAME}.log")
        if os.path.exists(log):
            with open(log, errors="replace") as f:
                lines = [l for l in f if "swcatalog" in l or "WARNING" in l or "CRITICAL" in l]
            rep.sections.append(("app log (swcatalog)", "".join(lines[-60:])))
