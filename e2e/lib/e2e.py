"""E2E テスト用ヘルパー (AT-SPI + xdotool)。

    from e2e import *
    app = get_app("e2e-testapp")
    entry = find(app, role="text")
    set_text(entry, "hello")
    click(find(app, role="push button", name="Say hello"))
    assert wait_until(lambda: find(app, role="label", name="Hello, hello!", timeout=0))
"""
import os
import re
import subprocess
import time

import gi

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi  # noqa: E402
import pyatspi  # noqa: E402

# 応答しないアプリで長時間ブロックしないよう D-Bus タイムアウトを短くする (ms)
Atspi.set_timeout(3000, 15000)

ARTIFACTS = os.environ.get("ARTIFACTS", "/tmp")

# 表示する状態 (それ以外は冗長なので省略)
INTERESTING_STATES = {
    "active", "checked", "editable", "enabled", "expanded", "focused",
    "pressed", "selected", "sensitive", "showing", "visible", "indeterminate",
}


class NotFound(AssertionError):
    pass


# --------------------------------------------------------------------------
# 待機
# --------------------------------------------------------------------------
def wait_until(fn, timeout=10.0, interval=0.2):
    """fn() が truthy を返すまで待つ。返り値をそのまま返す (タイムアウト時 None)。"""
    deadline = time.monotonic() + timeout
    while True:
        try:
            r = fn()
        except Exception:  # AT-SPI のツリーは変化中に例外を出しうる
            r = None
        if r:
            return r
        if time.monotonic() >= deadline:
            return None
        time.sleep(interval)


# --------------------------------------------------------------------------
# 取得
# --------------------------------------------------------------------------
def desktop():
    return pyatspi.Registry.getDesktop(0)


def list_apps():
    return [a for a in desktop() if a is not None]


def get_app(name, timeout=15.0):
    """アプリ名 (完全一致優先、なければ部分一致・大小無視) でアプリを取得。"""
    def _find():
        apps = list_apps()
        for a in apps:
            if a.name == name:
                return a
        for a in apps:
            if name.lower() in (a.name or "").lower():
                return a
        return None
    app = wait_until(_find, timeout)
    if not app:
        raise NotFound(f"app not found: {name!r} (apps: {[a.name for a in list_apps()]})")
    return app


# at-spi のバージョンで role 名が変わったもの (古い名前でも検索できるようにする)
ROLE_ALIASES = {"push button": "button", "check box": "check box", "toggle button": "toggle button"}


def _norm_role(r):
    r = (r or "").lower().replace("_", " ")
    return ROLE_ALIASES.get(r, r)


def _match(acc, role, name, name_re, showing):
    if role and _norm_role(acc.getRoleName()) != _norm_role(role):
        return False
    if name is not None and acc.name != name:
        return False
    if name_re and not re.search(name_re, acc.name or ""):
        return False
    if showing and not acc.getState().contains(pyatspi.STATE_SHOWING):
        return False
    return True


def find_all(root, role=None, name=None, name_re=None, showing=False, max_depth=50):
    """root 以下で条件に合う全ノードを幅優先で返す。role は getRoleName() (例: 'push button')。"""
    out, queue = [], [(root, 0)]
    while queue:
        acc, depth = queue.pop(0)
        if acc is None:
            continue
        try:
            if acc is not root and _match(acc, role, name, name_re, showing):
                out.append(acc)
            if depth < max_depth:
                queue.extend((c, depth + 1) for c in acc)
        except Exception:
            continue
    return out


def find(root, role=None, name=None, name_re=None, showing=False, timeout=10.0):
    """条件に合う最初のノード。timeout 秒まで待つ。見つからなければ NotFound。"""
    r = wait_until(lambda: (find_all(root, role, name, name_re, showing) or [None])[0], timeout)
    if r is None:
        raise NotFound(f"not found: role={role!r} name={name!r} name_re={name_re!r}")
    return r


# --------------------------------------------------------------------------
# 情報
# --------------------------------------------------------------------------
def extents(acc):
    """(x, y, w, h) 画面座標。Component を持たない場合 None。"""
    try:
        e = acc.queryComponent().getExtents(pyatspi.DESKTOP_COORDS)
        return (e.x, e.y, e.width, e.height)
    except NotImplementedError:
        return None


def center(acc):
    e = extents(acc)
    if not e or e[2] <= 0 or e[3] <= 0:
        raise NotFound(f"no on-screen extents for {describe(acc)}")
    return (e[0] + e[2] // 2, e[1] + e[3] // 2)


def states(acc):
    names = []
    for s in acc.getState().getStates():
        n = getattr(s, "value_nick", None) or str(s).lower().replace("state_", "")
        if n in INTERESTING_STATES:
            names.append(n)
    return sorted(names)


def get_text(acc):
    try:
        t = acc.queryText()
        return t.getText(0, t.characterCount)
    except NotImplementedError:
        return acc.name


def describe(acc):
    return f"[{acc.getRoleName()}] {acc.name!r}"


def dump(root, max_depth=30, showing_only=True, _depth=0, _lines=None):
    """ウィジェットツリーをテキストで返す。"""
    lines = [] if _lines is None else _lines
    if root is None or _depth > max_depth:
        return "\n".join(lines)
    try:
        st = states(root)
        if showing_only and _depth > 1 and "showing" not in st:
            return "\n".join(lines)
        line = "  " * _depth + describe(root)
        e = extents(root) if _depth > 0 else None
        if e and e[2] > 0 and e[3] > 0:
            line += f" @({e[0]},{e[1]} {e[2]}x{e[3]}) center=({e[0] + e[2] // 2},{e[1] + e[3] // 2})"
        if root.getRoleName() in ("text", "entry", "password text", "terminal"):
            txt = get_text(root)
            if txt:
                line += f" text={txt[:80]!r}"
        st_short = [s for s in st if s not in ("showing", "visible", "enabled", "sensitive")]
        if st_short:
            line += " {" + ",".join(st_short) + "}"
        if "sensitive" not in st and _depth > 1:
            line += " {insensitive}"
        lines.append(line)
        for c in root:
            dump(c, max_depth, showing_only, _depth + 1, lines)
    except Exception as ex:  # noqa: BLE001
        lines.append("  " * _depth + f"<error: {ex}>")
    return "\n".join(lines)


# --------------------------------------------------------------------------
# 操作
# --------------------------------------------------------------------------
def xdotool(*args):
    subprocess.run(["xdotool", *map(str, args)], check=True)


def click(acc, use_action=True):
    """AT-SPI のアクション (click/press/activate) を優先し、なければ中心座標をクリック。"""
    if use_action:
        try:
            act = acc.queryAction()
            names = [act.getName(i) for i in range(act.nActions)]
            for pref in ("click", "press", "activate", "toggle", "jump"):
                if pref in names:
                    act.doAction(names.index(pref))
                    return
        except NotImplementedError:
            pass
    x, y = center(acc)
    xdotool("mousemove", "--sync", x, y, "click", 1)


def click_xy(x, y, button=1):
    xdotool("mousemove", "--sync", x, y, "click", button)


def set_text(acc, text):
    """EditableText で直接設定 (日本語も確実に入る)。"""
    acc.queryEditableText().setTextContents(text)


def type_text(text, delay_ms=30):
    xdotool("type", "--clearmodifiers", "--delay", delay_ms, "--", text)


def key(*keys):
    xdotool("key", "--clearmodifiers", *keys)


def focus(acc):
    acc.queryComponent().grabFocus()


def screenshot(name=None):
    path = os.path.join(ARTIFACTS, "shots",
                        f"{name or 'shot'}-{time.strftime('%Y%m%d-%H%M%S')}.png")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    subprocess.run(["import", "-window", "root", path], check=True)
    return path
