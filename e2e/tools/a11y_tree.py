#!/usr/bin/env python3
"""AT-SPI のウィジェットツリーをテキスト出力する。

使い方:
  a11y_tree.py                 アクセシブルなアプリ一覧
  a11y_tree.py <アプリ名>       指定アプリのツリー (表示中のノードのみ)
  a11y_tree.py <アプリ名> --all 非表示ノードも含める
  a11y_tree.py <アプリ名> --depth N
  a11y_tree.py <アプリ名> --find button "OK"   条件に合うノードだけ出力

出力形式: [role] 'name' @(x,y wxh) center=(cx,cy) {states}
  center は click.sh にそのまま渡せる画面座標。
"""
import argparse
import sys

import e2e


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("app", nargs="?")
    ap.add_argument("--all", action="store_true", help="非表示ノードも出力")
    ap.add_argument("--depth", type=int, default=30)
    ap.add_argument("--find", nargs="+", metavar=("ROLE", "NAME"))
    ap.add_argument("--timeout", type=float, default=5.0)
    a = ap.parse_args()

    if not a.app:
        for app in e2e.list_apps():
            wins = [w.name for w in app]
            print(f"{app.name!r}  windows={wins}")
        return 0

    try:
        app = e2e.get_app(a.app, timeout=a.timeout)
    except e2e.NotFound as ex:
        print(ex, file=sys.stderr)
        return 1

    if a.find:
        role = a.find[0] or None
        name = a.find[1] if len(a.find) > 1 else None
        hits = e2e.find_all(app, role=role, name=name, showing=not a.all)
        for h in hits:
            print(e2e.dump(h, max_depth=0, showing_only=False))
        return 0 if hits else 1

    print(e2e.dump(app, max_depth=a.depth, showing_only=not a.all))
    return 0


if __name__ == "__main__":
    sys.exit(main())
