"""Snapshot and restore a node's settings over USB serial (Task 59: leave the board's settings as found).

    python settings_snapshot.py <port> save <snapshot.json> [log]
    python settings_snapshot.py <port> restore <snapshot.json> [log]
    python settings_snapshot.py <port> show [log]

One `cfg get <key>` per key (short lines: `cfg export` sends the whole file in one burst, and the S3's USB serial
dropped about half of it on every try, 9 Dec). The key list is read from src/cfgschema.h. The snapshot holds the
setup password, so it is written only where it is asked to (keep it outside the repository), never into Git;
node_serial keeps the password out of the log. Restore = `cfg set` for each key that differs, then `cfg save`.
"""
import json
import os
import re
import sys

from node_serial import Node

IDENT = ("name", "machine", "position", "side", "fwd_dir")
HERE = os.path.dirname(os.path.abspath(__file__))


def keys():
    src = open(os.path.join(HERE, "..", "src", "cfgschema.h"), encoding="utf-8").read()
    table = src[src.index("CFG_KEYS[] = {"):]
    table = table[:table.index("};")]
    return re.findall(r"CK_[A-Z]\((\w+)", table)


def get(n, k, tries=4):
    for _ in range(tries):
        l = n.cmd(f"cfg get {k}", r"^# cfg (get|%s=)" % re.escape(k), 2)
        m = re.match(r"^# cfg %s=(.*)$" % re.escape(k), l or "")
        if m:
            return m.group(1)
        n.wait(0.3)
    raise RuntimeError(f"cfg get {k}: {l}")


def export_once(n):
    """`cfg export` once; the parsed file, or None if text was lost (its length must equal the length it declares)."""
    n.mark(); n.send("cfg export")
    beg = n.expect(r"^# cfg export begin", 3)
    if not beg or not n.expect(r"^# cfg export end", 5):
        return None
    want = int(re.search(r"(\d+) bytes", beg).group(1))
    lines = n.text()
    i = max(k for k, l in enumerate(lines) if l.startswith("# cfg export begin"))
    j = max(k for k, l in enumerate(lines) if l.startswith("# cfg export end"))
    body = "\n".join(lines[i + 1:j])
    if len(body) != want:
        return None
    try:
        return json.loads(body)
    except ValueError:
        return None


def read_all(n):
    return {k: get(n, k) for k in keys()}


def ident(d):
    return {k: d.get(k) for k in IDENT}


def save(n, path):
    d = read_all(n)
    with open(path, "w", encoding="utf-8") as f:
        json.dump(d, f, indent=1)
    return d


def restore(n, path):
    want = json.load(open(path, encoding="utf-8"))
    n.cmd("x", r"^# ", 1)
    now = read_all(n)
    changed, refused = [], []
    for k, v in want.items():
        if now.get(k) == v:
            continue
        arg = v if (v and " " not in v) else f'"{v}"'
        r = n.cmd(f"cfg set {k} {arg}", r"^# cfg", 2)
        (changed if r and "refused" not in r else refused).append((k, r if k != "wifi_pass" else "(hidden)"))
    s = n.cmd("cfg save", r"^# cfg sav", 3)
    after = read_all(n)
    same = all(after.get(k) == v for k, v in want.items())
    return changed, refused, s, same, after


def main():
    port, what = sys.argv[1], sys.argv[2]
    rest = sys.argv[3:]
    if what in ("save", "restore"):
        path, log = rest[0], (rest[1] if len(rest) > 1 else None)
    else:
        path, log = None, (rest[0] if rest else None)
    n = Node(port, log)
    n.wait(1.5)
    st = n.cmd("s", r"^# status", 2)
    print("status:", (st or "-")[-60:])
    if what == "save":
        d = save(n, path)
        print("snapshot:", ident(d), f"{len(d)} keys, setup password {'present' if len(d.get('wifi_pass', '')) >= 8 else 'MISSING'}")
    elif what == "restore":
        changed, refused, s, same, after = restore(n, path)
        print("changed:", [k for k, _ in changed]); print("refused:", refused); print(s)
        print("after:", ident(after), "| every key as in the snapshot:", same)
    else:
        print("now:", ident(read_all(n)))
    n.close()


if __name__ == "__main__":
    main()
