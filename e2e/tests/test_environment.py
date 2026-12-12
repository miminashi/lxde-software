"""E2E 環境そのものの受け入れテスト。"""
import os
import re
import subprocess
import time

import e2e


def sh(*cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


# 1. LXDE デスクトップ (パネル付き) が起動している
def test_lxde_panel_running():
    assert sh("xdotool", "search", "--class", "lxpanel").stdout.strip()
    assert sh("pgrep", "-x", "openbox").returncode == 0


# 2. スクリーンショットが取得できる
def test_screenshot():
    path = sh("screenshot.sh").stdout.strip()
    assert os.path.exists(path)
    size = sh("identify", "-format", "%wx%h", path).stdout
    assert size == os.environ["SCREEN_GEOMETRY"].rsplit("x", 1)[0]


# 3. lxterminal に xdotool で文字入力できる
def test_lxterminal_typing(run_app):
    marker = f"/tmp/e2e-typed-{int(time.time())}"
    r = run_app("lxterminal", name="lxterminal")
    assert r.returncode == 0, r.stderr
    wid = re.search(r"window=(\S+)", r.stdout).group(1)
    sh("xdotool", "windowactivate", "--sync", str(int(wid, 16)))
    # ウィンドウ中央をクリックしてフォーカス → コマンド入力
    assert sh("click.sh", "500", "300").returncode == 0
    assert sh("type.sh", f"echo ok > {marker}").returncode == 0
    assert sh("type.sh", "--key", "Return").returncode == 0
    assert e2e.wait_until(lambda: os.path.exists(marker), 10), "typed command did not run"


# 4. AT-SPI でテストアプリのツリーを取得し、操作できる
def test_a11y_tree_and_interaction(run_app, testapp_bin):
    r = run_app(testapp_bin, name="e2e-testapp")
    assert r.returncode == 0, r.stderr
    tree = sh("a11y_tree.py", "e2e-testapp").stdout
    assert "[button] 'Say hello'" in tree, tree
    assert "center=(" in tree

    app = e2e.get_app("e2e-testapp")
    e2e.set_text(e2e.find(app, role="text", name="Name"), "世界")
    e2e.click(e2e.find(app, role="push button", name="Say hello"))
    assert e2e.wait_until(lambda: e2e.find_all(app, role="label", name="Hello, 世界!"), 5)

    # 座標クリック (xdotool) 経路も確認
    e2e.set_text(e2e.find(app, role="text", name="Name"), "xy")
    x, y = e2e.center(e2e.find(app, role="push button", name="Say hello"))
    sh("click.sh", str(x), str(y))
    assert e2e.wait_until(lambda: e2e.find_all(app, role="label", name="Hello, xy!"), 5)


# 5. クラッシュ時に gdb のバックトレースが残る
def test_gdb_backtrace(run_app, testapp_bin):
    log = os.path.join(os.environ["ARTIFACTS"], "logs", "crash-gdb.log")
    r = run_app("--gdb", "--no-wait", testapp_bin, "--crash", name="crash")
    assert r.returncode == 0, r.stderr

    def done():
        return os.path.exists(log) and "ALL THREADS" in open(log).read()
    assert e2e.wait_until(done, 30), open(log).read() if os.path.exists(log) else "no log"
    text = open(log).read()
    assert "SIGSEGV" in text
    assert re.search(r"#\d+ .*do_crash", text), text


# 6. PackageKit / polkit / AppStream (開発対象アプリのバックエンド)
def test_packagekit_resolve():
    r = sh("pkcon", "resolve", "bash", timeout=120)
    assert "bash" in r.stdout and r.returncode == 0, r.stdout + r.stderr


def test_appstream_catalog():
    r = sh("appstreamcli", "search", "terminal", timeout=120)
    assert r.returncode == 0 and "Identifier:" in r.stdout, r.stdout[:2000] + r.stderr


def test_packagekit_install_via_polkit():
    """dev ユーザーが polkit ルール経由でパスワードなしにインストール/削除できる。"""
    r = sh("pkcon", "-y", "install", "sl", timeout=300)
    assert r.returncode == 0, r.stdout[-2000:] + r.stderr
    assert os.path.exists("/usr/games/sl")
    r = sh("pkcon", "-y", "remove", "sl", timeout=300)
    assert r.returncode == 0, r.stdout[-2000:] + r.stderr


def test_games_launchable_from_menu():
    """/usr/games のゲームも、デスクトップ (lxpanel のメニュー) から起動できる。

    GIO は desktop ファイルの Exec を PATH で探し、見つからないと無効とみなす
    (lxpanel は "Invalid desktop entry file" を出す)。実機の一般ユーザーと同じく
    PATH に /usr/games が要る。
    """
    pid = subprocess.run(["pgrep", "-x", "lxpanel"], capture_output=True, text=True).stdout.split()
    assert pid, "lxpanel が動いていない"
    with open(f"/proc/{pid[0]}/environ", "rb") as f:
        env = dict(kv.split(b"=", 1) for kv in f.read().split(b"\0") if b"=" in kv)
    assert "/usr/games" in env[b"PATH"].decode().split(":"), env[b"PATH"]

    # /usr/games だけにある Exec の desktop ファイルを、lxpanel と同じ PATH で GIO に読ませる
    code = ("import sys; from gi.repository import Gio; "
            "sys.exit(0 if Gio.DesktopAppInfo.new_from_filename(sys.argv[1]) else 1)")
    desktop = "/tmp/e2e-games-path.desktop"
    with open(desktop, "w") as f:
        f.write("[Desktop Entry]\nType=Application\nName=e2e\nExec=e2e-games-path-probe\n")
    probe = "/usr/games/e2e-games-path-probe"
    subprocess.run(["sudo", "install", "-m", "755", "/bin/true", probe], check=True)
    try:
        r = subprocess.run(["python3", "-c", code, desktop], env={**os.environ, "PATH": env[b"PATH"].decode()})
        assert r.returncode == 0, "Exec が /usr/games にある desktop ファイルを GIO が読めない"
    finally:
        subprocess.run(["sudo", "rm", "-f", probe])
        os.remove(desktop)
