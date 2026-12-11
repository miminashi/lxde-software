import os
import subprocess

import pytest

import e2e

HERE = os.path.dirname(os.path.abspath(__file__))
TESTAPP_DIR = os.path.join(HERE, "..", "testapps")
TESTAPP = os.path.join(TESTAPP_DIR, "build", "e2e-testapp")


@pytest.fixture(scope="session", autouse=True)
def desktop_ready():
    subprocess.run(["desktop_ready.sh", "60"], check=True)


@pytest.fixture(scope="session")
def testapp_bin():
    subprocess.run(["make", "-s", "-C", TESTAPP_DIR], check=True)
    return TESTAPP


@pytest.fixture
def run_app():
    """run_app.sh で起動し、テスト終了時に停止する。失敗時はスクリーンショットを残す。"""
    started = []

    def _run(*args, name):
        r = subprocess.run(["run_app.sh", "--name", name, *args],
                           capture_output=True, text=True)
        started.append(name)
        return r

    yield _run
    for name in started:
        subprocess.run(["stop_app.sh", name], capture_output=True)


@pytest.hookimpl(hookwrapper=True)
def pytest_runtest_makereport(item, call):
    outcome = yield
    rep = outcome.get_result()
    if rep.when == "call" and rep.failed:
        path = e2e.screenshot(f"FAIL-{item.name}")
        rep.sections.append(("screenshot", path))
