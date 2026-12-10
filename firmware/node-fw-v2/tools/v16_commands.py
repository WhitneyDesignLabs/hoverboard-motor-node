"""Task 58: every v1.6 serial command once, on a bare board (nothing wired), replies recorded as a reference.

    python v16_commands.py <port> <out.json> <log>

Run against v1.6 to make the reference, then against v2 (mode serial, sim off) and compare with
compare_commands.py: v2 must answer every command the same, apart from the fields v2 appends to the end of the
status and R lines. Motion commands here are small (p 2, rev 1, v/pos with no encoder: output stays tiny or 0) and
must only be run on a bare board, where no pin is connected.
"""
import json
import sys

from node_serial import Node

# (command, regex of the reply to wait for, seconds, keepalive while waiting)
CMDS = [
    ("s", r"^# status", 2, False),
    ("k", None, 0.4, False),
    ("z", r"^# zeroed", 2, False),
    ("r", r"^S pos=", 2, False),
    ("t", r"^# tuning", 2, False), ("t", r"^# tuning", 2, False),
    ("e", r"^# edge log", 2, False), ("e", r"^# edge log", 2, False),
    ("meas", r"^M speed", 4, False),
    ("cap 13", r"^# cap", 2, False),
    ("cap 150", r"^# cap", 2, False), ("cap 13", r"^# cap", 2, False),
    ("mode pwm", r"^# status", 2, False),
    ("mode dac", r"^# mode dac", 2, False),
    ("dir r", r"^# dir=", 2, False), ("dir f", r"^# dir=", 2, False),
    ("brake on", r"^# brake ON", 2, False), ("p 2", r"refused", 2, False), ("v 0.1", r"refused", 2, False),
    ("brake off", r"^# brake off", 2, False),
    ("brake 200", r"timed release", 2, False),
    ("brake", r"usage", 2, False),
    ("p 2", r"^# target", 2, True), ("", r"^# stop", 3, True),
    ("p 50", r"^# target", 2, True), ("x", r"^# stop", 2, False),
    ("p 2", r"^# target", 2, False), ("", r"^# stop \(watchdog\)", 3, False),
    ("rev 1", r"rev done|rev ended", 9, True),
    ("rev 99", r"refused", 2, False), ("rev", r"usage|\?", 2, False),
    ("stopcmp 1", r"stopcmp (done|ended)|^B brake", 25, True), ("x", None, 0.5, False),
    ("brakerev 1 100", r"^G |brakerev (done|ended)", 15, True), ("x", None, 0.5, False),
    ("brakep 1", r"refused", 2, False),
    ("v 0", r"^# v ", 2, True), ("x", r"loop off", 2, False),
    ("v 9", r"usage", 2, False),
    ("pos 0", r"^# pos hold", 2, True), ("x", r"loop off", 2, False),
    ("wig 5 500 1", r"^# wig", 2, True), ("x", r"loop off", 2, False),
    ("wig 0 1", r"usage", 2, False),
    ("ftest q", r"only with a loop", 2, False),
    ("kp 4", r"^# kp", 2, False), ("kp 999", r"range", 2, False), ("ki 30", r"^# ki", 2, False),
    ("kv 14", r"^# kv", 2, False), ("d0 2", r"^# d0", 2, False), ("kpp 6", r"^# kpp", 2, False),
    ("vmax 0.5", r"^# vmax", 2, False), ("slew 400", r"^# slew", 2, False), ("pdz 1", r"^# pdz", 2, False),
    ("pdz 99", r"range", 2, False), ("cpr 328", r"^# cpr", 2, False), ("cpr 5", r"range", 2, False),
    ("ilim 0", r"^# ilim", 2, False), ("kb 0", r"^# kb", 2, False), ("kbe 0.05", r"^# kbe", 2, False),
    ("lgp 3.5", r"^# lgp", 2, False), ("lgd 400", r"^# lgd", 2, False), ("lgw 60", r"^# lgw", 2, False),
    ("sgp 10", r"^# sgp", 2, False), ("sgv 0.2", r"^# sgv", 2, False), ("sgd 500", r"^# sgd", 2, False),
    ("clear", r"^# (fault cleared|clear)", 2, False),
    ("defaults", r"^# status", 2, False),
    ("load", r"^# status", 2, False),
    ("erase", r"^# status", 2, False),
    ("foo", r"^# \?", 2, False),
    ("s", r"^# status", 2, False),
]


def main():
    port, out, logp = sys.argv[1], sys.argv[2], sys.argv[3]
    n = Node(port, logp)
    boot = n.reset(3.0)
    res = {"boot": boot, "cmds": []}
    for c, pat, secs, ka in CMDS:
        n.mark()
        n.keepalive = ka
        n.send(c)
        hit = n.expect(pat, secs) if pat else None
        n.wait(0.3 if pat else secs)
        n.keepalive = False
        replies = [l for l in n.text() if not l.startswith(("R ms=", "L ", "V ", "K ", "P pass", "T A"))]
        res["cmds"].append({"cmd": c, "want": pat, "hit": hit, "replies": replies[:40]})
        print(f"{c!r:22} -> {hit if pat else '(no reply expected)'}")
    n.send("x")
    n.wait(0.5)
    n.close()
    with open(out, "w", encoding="utf-8") as f:
        json.dump(res, f, indent=1)


if __name__ == "__main__":
    main()
