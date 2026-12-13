"""lxde-software (app/) の E2E テスト。

初期スコープ: カテゴリ表示・検索・詳細表示、インストール / 削除、インストール済み一覧、更新の確認。
テストは定義順に 1 つのアプリインスタンスを操作する (起動時のカタログ読み込みを毎回しないため)。

テスト用パッケージは環境変数 LS_TEST_PKG / LS_TEST_APP_NAME で変更できる。
"""
import os
import subprocess
import time

import pytest

import e2e

ROOT = "/work"
BUILD = os.path.join(ROOT, "build")
BIN = os.path.join(BUILD, "app", "lxde-software")
APP_NAME = "lxde-software"

TEST_PKG = os.environ.get("LS_TEST_PKG", "galculator")
# Debian の AppStream カタログ上の表示名 (galculator は小文字のまま登録されている)
TEST_APP = os.environ.get("LS_TEST_APP_NAME", "galculator")

INSTALL_TIMEOUT = 300
TAB_ROLES = ("radio button", "toggle button", "push button")


def sh(*cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def pkg_installed(name):
    r = sh("dpkg-query", "-W", "-f=${Status}", name)
    return r.returncode == 0 and "install ok installed" in r.stdout


# --------------------------------------------------------------------------
# fixture
# --------------------------------------------------------------------------
@pytest.fixture(scope="module")
def app_bin():
    # LS_APP_BIN を指定すると、インストール済みのバイナリ (deb など) をテストする
    if os.environ.get("LS_APP_BIN"):
        return os.environ["LS_APP_BIN"]
    if not os.path.exists(os.path.join(BUILD, "build.ninja")):
        subprocess.run(["meson", "setup", BUILD, ROOT], check=True)
    subprocess.run(["ninja", "-C", BUILD], check=True)
    return BIN


# スクリーンショット検証用の fixture アプリ (Debian の実カタログの URL は 404 のため)
SHOT_PORT = 8765
SHOT_APP = "Lxsfixture Screenshots"
SHOT_SEARCH = "lxsfixture"
APP_LANG = "ja_JP.UTF-8"
# 翻訳のあるアプリ (Debian のカタログに ja の名前・紹介文がある)
L10N_PKG = "aisleriot"
L10N_NAME = "Aisleriot ソリティア"
L10N_SUMMARY = "いろいろなソリティアゲームを楽しんでください"
SHOT_METAINFO = "/usr/share/metainfo/lxde-software-e2e.metainfo.xml"
SHOT_DESKTOP = "/usr/share/applications/lxde-software-e2e.desktop"
# スクリーンショットがすべて 404 になる fixture アプリ
BROKEN_APP = "Lxsbroken Screenshots"
BROKEN_SEARCH = "lxsbroken"
BROKEN_METAINFO = "/usr/share/metainfo/lxde-software-e2e-broken.metainfo.xml"
BROKEN_DESKTOP = "/usr/share/applications/lxde-software-e2e-broken.desktop"


@pytest.fixture(scope="module")
def screenshot_fixture(tmp_path_factory):
    d = tmp_path_factory.mktemp("shots")
    for name, color, size in (("shot1.png", "steelblue", "800x450"), ("shot1_thumb.png", "steelblue", "400x225"),
                              ("shot2.png", "darkorange", "800x450"), ("shot2_thumb.png", "darkorange", "400x225")):
        subprocess.run(["convert", "-size", size, f"xc:{color}", "-gravity", "center",
                        "-pointsize", "48", "-fill", "white", "-annotate", "0", name, str(d / name)],
                       check=True)
    server = subprocess.Popen(["python3", "-m", "http.server", str(SHOT_PORT), "--bind", "127.0.0.1",
                               "--directory", str(d)],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    base = f"http://127.0.0.1:{SHOT_PORT}"

    def shot(i, caption, exists=True):
        stem = f"shot{i}" if exists else f"missing{i}"
        return f"""
    <screenshot{' type="default"' if i == 1 else ''}>
      <caption>{caption}</caption>
      <image type="source" width="800" height="450">{base}/{stem}.png</image>
      <image type="thumbnail" width="400" height="225">{base}/{stem}_thumb.png</image>
    </screenshot>"""

    metainfo = f"""<?xml version="1.0" encoding="UTF-8"?>
<component type="desktop-application">
  <id>lxde-software-e2e</id>
  <name>{SHOT_APP}</name>
  <summary>Fixture for lxde-software screenshot tests</summary>
  <metadata_license>CC0-1.0</metadata_license>
  <project_license>CC0-1.0</project_license>
  <pkgname>lxde-software-e2e-fixture</pkgname>
  <launchable type="desktop-id">lxde-software-e2e.desktop</launchable>
  <description><p>Screenshot test fixture.</p></description>
  <screenshots>{shot(1, "First screenshot")}{shot(2, "Second screenshot")}{shot(3, "Missing screenshot", exists=False)}
  </screenshots>
</component>
"""
    desktop = f"""[Desktop Entry]
Type=Application
Name={SHOT_APP}
Exec=true
Icon=applications-utilities
Categories=Utility;
NoDisplay=false
"""
    broken_metainfo = f"""<?xml version="1.0" encoding="UTF-8"?>
<component type="desktop-application">
  <id>lxde-software-e2e-broken</id>
  <name>{BROKEN_APP}</name>
  <summary>Fixture whose screenshots are all missing</summary>
  <metadata_license>CC0-1.0</metadata_license>
  <project_license>CC0-1.0</project_license>
  <pkgname>lxde-software-e2e-broken-fixture</pkgname>
  <launchable type="desktop-id">lxde-software-e2e-broken.desktop</launchable>
  <description><p>Broken screenshot test fixture.</p></description>
  <screenshots>{shot(1, "Missing 1", exists=False)}{shot(2, "Missing 2", exists=False)}
  </screenshots>
</component>
"""
    broken_desktop = desktop.replace(f"Name={SHOT_APP}", f"Name={BROKEN_APP}")
    for path, content in ((SHOT_METAINFO, metainfo), (SHOT_DESKTOP, desktop),
                          (BROKEN_METAINFO, broken_metainfo), (BROKEN_DESKTOP, broken_desktop)):
        subprocess.run(["sudo", "tee", path], input=content, text=True, check=True,
                       stdout=subprocess.DEVNULL)
    yield base
    server.terminate()
    subprocess.run(["sudo", "rm", "-f", SHOT_METAINFO, SHOT_DESKTOP, BROKEN_METAINFO, BROKEN_DESKTOP],
                   check=False)


@pytest.fixture(scope="module")
def app(app_bin, screenshot_fixture):
    # テスト用パッケージは未インストールの状態から始める
    if pkg_installed(TEST_PKG):
        subprocess.run(["sudo", "apt-get", "remove", "-y", TEST_PKG], check=True,
                       capture_output=True)
    # 日本語のデスクトップと同じロケールで起動する (コンテナ全体は LANG=C.UTF-8)
    r = sh("env", f"LANG={APP_LANG}", "run_app.sh", "--name", APP_NAME, "--timeout", "60", app_bin)
    assert r.returncode == 0, r.stdout + r.stderr
    acc = e2e.get_app(APP_NAME, timeout=30)
    # カタログの読み込みが終わると検索欄が有効になる
    search = e2e.find(acc, role="text", name="検索", timeout=30)
    assert e2e.wait_until(lambda: "sensitive" in e2e.states(search), 120), \
        "カタログの読み込みが終わらない\n" + e2e.dump(acc)
    yield acc
    sh("stop_app.sh", APP_NAME)
    if pkg_installed(TEST_PKG):
        sh("sudo", "apt-get", "remove", "-y", TEST_PKG)


# --------------------------------------------------------------------------
# helper
# --------------------------------------------------------------------------
def tab(app, name):
    def _find():
        for acc in e2e.find_all(app, name=name, showing=True):
            if acc.getRoleName() in TAB_ROLES:
                return acc
        return None
    acc = e2e.wait_until(_find, 10)
    assert acc, f"タブ {name!r} がない\n" + e2e.dump(app)
    return acc


def button(app, name, timeout=10.0):
    return e2e.find(app, role="push button", name=name, showing=True, timeout=timeout)


def go_back_to_categories(app):
    """詳細・一覧からカテゴリ一覧に戻る。"""
    for _ in range(3):
        backs = e2e.find_all(app, role="push button", name="戻る", showing=True)
        if not backs:
            break
        e2e.click(backs[0])
        e2e.wait_until(lambda: False, 0.5)


def icon_source(root):
    """root 以下のアプリアイコン (accessible name「アイコン」) の取得元。description に入っている。"""
    for acc in e2e.find_all(root, name="アイコン", showing=True):
        if acc.getRoleName() in ("icon", "image"):
            return acc.description
    return None


def details_shown(app):
    """詳細ページが表示されている (インストール / 削除ボタンがある)。"""
    return any(e2e.find_all(app, role="push button", name=n, showing=True) for n in ("インストール", "削除"))


def open_details_by_search(app, text, app_name):
    e2e.click(tab(app, "探す"))
    e2e.set_text(e2e.find(app, role="text", name="検索"), text)
    e2e.find(app, role="label", name_re=f"「{text}」の検索結果", showing=True, timeout=15)
    for _ in range(3):
        row = e2e.find(app, role="list item", name=app_name, showing=True, timeout=15)
        e2e.click(row)
        if e2e.wait_until(lambda: details_shown(app), 5):
            break
    assert details_shown(app), f"{app_name} の詳細が開かない\n" + e2e.dump(app)
    e2e.find(app, role="label", name=app_name, showing=True, timeout=10)


# --------------------------------------------------------------------------
# tests (定義順に実行される)
# --------------------------------------------------------------------------
def test_tabs(app):
    for name in ("探す", "インストール済み", "更新"):
        tab(app, name)


def test_category_list(app):
    e2e.click(tab(app, "探す"))
    e2e.click(button(app, "ユーティリティ"))
    e2e.find(app, role="label", name_re=r"^ユーティリティ \(\d+ 件\)$", showing=True, timeout=15)
    lst = e2e.find(app, name="アプリ一覧", showing=True)
    assert e2e.wait_until(lambda: lst.childCount > 0, 10), "カテゴリのアプリ一覧が空"
    e2e.screenshot("ls-category")
    go_back_to_categories(app)
    button(app, "ユーティリティ")


# 件数の多いカテゴリ (Debian のカタログで 50 件を超える)
BIG_CATEGORIES = ("ゲーム", "ユーティリティ", "開発")


def test_category_responsive(app):
    """件数の多いカテゴリを押しても、アプリが固まらない (取得はスレッド、行は少しずつ足す)。"""
    e2e.click(tab(app, "探す"))
    search = e2e.find(app, role="text", name="検索")
    worst = {}
    for name in BIG_CATEGORIES:
        go_back_to_categories(app)
        e2e.click(button(app, name))
        worst[name] = probe_latency(search, 2.0)
        e2e.find(app, role="label", name_re=rf"{name} \(\d+ 件\)", showing=True, timeout=15)
    print("category latency (s):", {k: round(v, 3) for k, v in worst.items()})
    e2e.screenshot("ls-category-big")
    go_back_to_categories(app)
    assert max(worst.values()) < 0.5, f"カテゴリを押すと固まる: {worst}"


def test_category_more_rows(app):
    """件数の多いカテゴリは 50 件まで行にし、「さらに表示」で増やせる。"""
    e2e.click(tab(app, "探す"))
    go_back_to_categories(app)
    e2e.click(button(app, "ゲーム"))
    title = e2e.find(app, role="label", name_re=r"^ゲーム \(\d+ 件\)", showing=True, timeout=15)
    total = int(title.name.split("(")[1].split()[0])
    assert total > 50, title.name
    rows = e2e.wait_until(lambda: (r := app_list_rows(app)) and len(r) == 51 and r, 10)
    assert rows, f"行の数が 51 (50 + さらに表示) でない: {len(app_list_rows(app))}"
    assert rows[-1].name == f"さらに表示 (残り {total - 50} 件)", rows[-1].name
    e2e.focus(rows[-1])
    e2e.key("Return")
    expect = min(200, total) + (1 if total > 200 else 0)
    assert e2e.wait_until(lambda: len(app_list_rows(app)) == expect, 15), \
        f"さらに表示で増えない: {len(app_list_rows(app))} (期待 {expect})"
    go_back_to_categories(app)


def test_search(app):
    e2e.click(tab(app, "探す"))
    e2e.set_text(e2e.find(app, role="text", name="検索"), TEST_PKG)
    e2e.find(app, role="label", name_re=f"「{TEST_PKG}」の検索結果", showing=True)
    e2e.find(app, role="list item", name=TEST_APP, showing=True, timeout=15)
    e2e.screenshot("ls-search")


def typing_latencies(app, text, probe_s=1.0):
    """検索欄に text を 1 文字ずつ打ち、打つたびに probe_s 秒の間 AT-SPI で検索欄を読み続ける。
    AT-SPI の応答はアプリのメインループが返すので、読み取りにかかった最大の時間が
    「固まっていた時間」になる。文字ごとの最大値 (秒) を返す。"""
    search = e2e.find(app, role="text", name="検索")
    e2e.set_text(search, "")
    e2e.focus(search)
    worst = []
    for ch in text:
        e2e.type_text(ch, delay_ms=0)
        worst.append(probe_latency(search, probe_s))
    return worst


def probe_latency(acc, seconds):
    """seconds 秒の間 AT-SPI で acc の文字列を読み続け、読み取りにかかった最大の時間 (秒) を返す。
    AT-SPI の応答はアプリのメインループが返すので、これが「固まっていた時間」になる。"""
    end = time.monotonic() + seconds
    worst = 0.0
    while time.monotonic() < end:
        t0 = time.monotonic()
        e2e.get_text(acc)
        worst = max(worst, time.monotonic() - t0)
        time.sleep(0.02)
    return worst


def test_search_responsive(app):
    """検索欄に 1 文字ずつ打っても、アプリが固まらない (検索はメインループの外で行う)。"""
    e2e.click(tab(app, "探す"))
    worst = typing_latencies(app, "games")
    print("search typing latency (s):", [round(w, 3) for w in worst])
    assert max(worst) < 0.5, f"入力のたびに固まっている: {[round(w, 3) for w in worst]}"
    e2e.find(app, role="label", name_re="「games」の検索結果", showing=True, timeout=15)
    e2e.screenshot("ls-search-typing")


def app_list_rows(app):
    lst = e2e.find(app, name="アプリ一覧", showing=True)
    # 前の結果の行は隠してから少しずつ消すので、表示されている行だけを数える
    return [c for c in (lst.getChildAtIndex(i) for i in range(lst.childCount))
            if c is not None and "visible" in e2e.states(c)]


def test_search_one_letter(app):
    """英字 1 文字では検索しない (全件が当たるだけなので)。表示は前のまま。"""
    search = e2e.find(app, role="text", name="検索")
    e2e.set_text(search, "")
    e2e.find(app, role="push button", name="ゲーム", showing=True, timeout=10)
    e2e.set_text(search, "a")
    time.sleep(1.5)
    assert not e2e.find_all(app, role="label", name_re="「a」の検索結果", showing=True)
    e2e.find(app, role="push button", name="ゲーム", showing=True)


def test_search_more_rows(app):
    """結果が多いときは 50 件まで行にし、「さらに表示」で増やせる。"""
    e2e.set_text(e2e.find(app, role="text", name="検索"), "game")
    title = e2e.find(app, role="label", name_re=r"「game」の検索結果 \(\d+ 件\)", showing=True, timeout=15)
    total = int(title.name.split("(")[1].split()[0])
    assert total > 50, title.name
    rows = e2e.wait_until(lambda: (r := app_list_rows(app)) and len(r) == 51 and r, 10)
    assert rows, f"行の数が 51 (50 + さらに表示) でない: {len(app_list_rows(app))}"
    assert rows[-1].name == f"さらに表示 (残り {total - 50} 件)", rows[-1].name
    # 行は画面の外にあるので、フォーカスを移して Enter で押す
    e2e.focus(rows[-1])
    e2e.key("Return")
    expect = min(200, total) + (1 if total > 200 else 0)
    assert e2e.wait_until(lambda: len(app_list_rows(app)) == expect, 10), \
        f"さらに表示で増えない: {len(app_list_rows(app))} (期待 {expect})"
    # 後のテストのために、テスト用パッケージの検索結果に戻す
    e2e.set_text(e2e.find(app, role="text", name="検索"), TEST_PKG)
    e2e.find(app, role="label", name_re=f"「{TEST_PKG}」の検索結果", showing=True, timeout=15)
    e2e.find(app, role="list item", name=TEST_APP, showing=True, timeout=15)


def test_icon_cache_exists():
    """DEP-11 のアイコンキャッシュ (apt-config-icons で取得) が展開されている。"""
    r = sh("bash", "-c", "ls -d /var/lib/swcatalog/icons/*/64x64")
    assert r.returncode == 0 and r.stdout.strip(), \
        "アイコンキャッシュがない (apt-config-icons と apt update を確認)"


def test_icons(app):
    row = e2e.find(app, role="list item", name=TEST_APP, showing=True)
    src = e2e.wait_until(lambda: icon_source(row), 5)
    assert src in ("cached", "local", "stock", "theme"), f"一覧のアイコンが汎用のまま: {src!r}"
    # 検索結果の他のアプリも、ほとんどが実際のアイコンになっている
    lst = e2e.find(app, name="アプリ一覧", showing=True)
    sources = [icon_source(r) for r in e2e.find_all(lst, role="list item", showing=True)]
    assert sources and sources.count("generic") < len(sources), sources


def test_details(app):
    row = e2e.find(app, role="list item", name=TEST_APP, showing=True)
    e2e.click(row)
    e2e.find(app, role="label", name=TEST_APP, showing=True)
    button(app, "インストール")
    # スクリーンショットの帯で詳細が長くなり、画面外 (showing でない) になりうる
    pkg = e2e.find(app, role="label", name="パッケージ")
    assert e2e.get_text(pkg) == TEST_PKG
    assert icon_source(app) in ("cached", "local", "stock", "theme"), "詳細のアイコンが汎用のまま"
    e2e.screenshot("ls-details")


def test_install(app):
    assert not pkg_installed(TEST_PKG)
    e2e.click(button(app, "インストール"))
    remove = e2e.wait_until(
        lambda: e2e.find_all(app, role="push button", name="削除", showing=True), INSTALL_TIMEOUT)
    assert remove, "インストールが終わらない\n" + e2e.dump(app)
    assert not e2e.find_all(app, role="label", name="エラー", showing=True)
    assert pkg_installed(TEST_PKG)
    e2e.screenshot("ls-installed-details")


def test_installed_page(app):
    e2e.click(tab(app, "インストール済み"))
    lst = e2e.find(app, name="インストール済みアプリ一覧", showing=True)
    assert e2e.wait_until(lambda: e2e.find_all(lst, role="list item", name=TEST_APP), 10), \
        "インストール済み一覧にない\n" + e2e.dump(app)
    e2e.screenshot("ls-installed-page")


def test_remove(app):
    lst = e2e.find(app, name="インストール済みアプリ一覧", showing=True)
    e2e.click(e2e.find(lst, role="list item", name=TEST_APP, showing=True))
    e2e.click(button(app, "削除"))
    inst = e2e.wait_until(
        lambda: e2e.find_all(app, role="push button", name="インストール", showing=True),
        INSTALL_TIMEOUT)
    assert inst, "削除が終わらない\n" + e2e.dump(app)
    assert not pkg_installed(TEST_PKG)
    # インストール済み一覧からも消える
    e2e.click(tab(app, "インストール済み"))
    lst = e2e.find(app, name="インストール済みアプリ一覧", showing=True)
    assert e2e.wait_until(lambda: not e2e.find_all(lst, role="list item", name=TEST_APP), 10)


def test_updates_page(app):
    e2e.click(tab(app, "更新"))

    def status():
        for acc in e2e.find_all(app, role="label", showing=True):
            n = acc.name or ""
            if n == "利用可能な更新はありません" or n.endswith("件の更新があります"):
                return n
        return None

    assert e2e.wait_until(status, 120), "更新一覧の取得が終わらない\n" + e2e.dump(app)
    # 「更新を確認」(リポジトリのメタデータ更新) もエラーなく終わる
    e2e.click(button(app, "更新を確認"))
    check = button(app, "更新を確認")
    assert e2e.wait_until(lambda: "sensitive" not in e2e.states(check), 5) or status()
    assert e2e.wait_until(lambda: "sensitive" in e2e.states(check) and status(), 300), \
        "更新の確認が終わらない\n" + e2e.dump(app)
    assert not e2e.find_all(app, role="label", name="エラー", showing=True), e2e.dump(app)
    e2e.screenshot("ls-updates")


# --------------------------------------------------------------------------
# スクリーンショット
# --------------------------------------------------------------------------
def shot_states(app):
    """表示中の「スクリーンショット N」の状態 (description) を {N: state} で返す。"""
    out = {}
    for acc in e2e.find_all(app, name_re=r"^スクリーンショット \d+$", showing=True):
        out[int(acc.name.split()[-1])] = acc.description
    return out


def test_screenshots_loaded(app):
    go_back_to_categories(app)
    open_details_by_search(app, SHOT_SEARCH, SHOT_APP)
    ok = e2e.wait_until(lambda: (lambda st: st if st.get(1) == "loaded" and st.get(2) == "loaded"
                                 and st.get(3) == "error" else None)(shot_states(app)), 30)
    assert ok, f"スクリーンショットの状態が想定と違う: {shot_states(app)}\n" + e2e.dump(app)
    e2e.screenshot("ls-screenshots")


def test_screenshot_viewer(app):
    thumb = e2e.find(app, name="スクリーンショット 1", showing=True)
    e2e.click(thumb)
    dialog = e2e.find(app, role="dialog", name="スクリーンショット", timeout=10)
    assert e2e.wait_until(lambda: dialog.description == "loaded", 15), \
        f"拡大表示の状態: {dialog.description!r}"
    e2e.screenshot("ls-screenshot-viewer")
    e2e.click(e2e.find(dialog, role="push button", name="閉じる"))
    assert e2e.wait_until(
        lambda: not e2e.find_all(app, role="dialog", name="スクリーンショット", showing=True), 10)


def test_localized_name(app):
    """アプリ名・紹介文がロケール (ja_JP) の翻訳で表示され、日本語でも検索できる。"""
    go_back_to_categories(app)
    open_details_by_search(app, L10N_PKG, L10N_NAME)
    e2e.find(app, role="label", name=L10N_SUMMARY, showing=True, timeout=10)
    e2e.screenshot("ls-l10n-details")
    go_back_to_categories(app)
    e2e.click(tab(app, "探す"))
    e2e.set_text(e2e.find(app, role="text", name="検索"), "ソリティア")
    e2e.find(app, role="label", name_re="「ソリティア」の検索結果", showing=True, timeout=15)
    e2e.find(app, role="list item", name=L10N_NAME, showing=True, timeout=15)
    e2e.screenshot("ls-l10n-search")


def debian_media_reachable():
    try:
        import urllib.request
        urllib.request.urlopen("https://appstream.debian.org/data/", timeout=10)
        return True
    except Exception:  # noqa: BLE001
        return False


def test_screenshots_all_failed_hidden(app):
    """スクリーンショットがすべて取得できないアプリでは、帯ごと隠れる。"""
    go_back_to_categories(app)
    open_details_by_search(app, BROKEN_SEARCH, BROKEN_APP)
    assert e2e.wait_until(lambda: not shot_states(app), 15), \
        f"取得できないスクリーンショットの帯が残っている: {shot_states(app)}"
    e2e.screenshot("ls-screenshots-hidden")


def test_screenshots_debian_latest_catalog(app):
    """apt のカタログ (Debian trixie のミラー) は古い URL を指していて 404 になるが、
    アプリが配布元の最新カタログで URL を引き直し、実際のスクリーンショットが表示される。"""
    if not debian_media_reachable():
        pytest.skip("appstream.debian.org に接続できない")
    go_back_to_categories(app)
    open_details_by_search(app, TEST_PKG, TEST_APP)
    st = e2e.wait_until(lambda: (lambda x: x if x and all(v in ("loaded", "error") for v in x.values())
                                 else None)(shot_states(app)), 120)
    assert st and all(v == "loaded" for v in st.values()), f"スクリーンショットの状態: {shot_states(app)}"
    cache = os.path.expanduser("~/.cache/lxde-software/catalogs")
    assert any(f.endswith(".yml.gz") for f in os.listdir(cache)), "最新カタログのキャッシュがない"
    e2e.screenshot("ls-screenshots-debian")
