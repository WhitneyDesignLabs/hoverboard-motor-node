"""Compare v16_commands.py results: v1.6 reference against v2 (Task 58 Stage 2 gate).

    C:\\Python38\\python.exe compare_commands.py <v16.json> <v2.json> [report.md]

Per command: the reply lines are compared after removing only the fields v2 appends (" in=.. sim=.." on R lines,
" | in=.. sim=.. wifi=.." on status lines). EXACT = identical text. SHAPE = identical once every number is masked
(so a different value, e.g. a default gain, shows as SHAPE). DIFF = the text differs beyond numbers: listed in full.
"""
import json
import re
import sys

# Task 82 (v2.8): " flt= stop= stops=" after them (R lines) and " | flt= stop= stops=" (status), removed the same way;
# Task 84 (v2.9): R lines then end in " vt= en= arm= ph= rx= rxsame=", removed with them
SUFFIX = [re.compile(r" \| in=\S+ sim=\d wifi=\S+( \| flt=\d+ stop=\d+ stops=\d+)?$"),
          re.compile(r" in=\S+ sim=\d( flt=\d+ stop=\d+ stops=\d+( vt=[-+]\d+\.\d{3} en=\S+ arm=\S+ ph=\S+ rx=\S+ rxsame=\S+)?)?$")]
NUM = re.compile(r"[-+]?\d+(\.\d+)?")


def norm(line):
    for rx in SUFFIX:
        line = rx.sub("", line)
    return line


def main():
    a = json.load(open(sys.argv[1], encoding="utf-8"))
    b = json.load(open(sys.argv[2], encoding="utf-8"))
    out = []
    counts = {"EXACT": 0, "SHAPE": 0, "DIFF": 0}
    for ca, cb in zip(a["cmds"], b["cmds"]):
        assert ca["cmd"] == cb["cmd"]
        ra = [norm(x) for x in ca["replies"] if not x.startswith(("M speed",))]
        rb = [norm(x) for x in cb["replies"] if not x.startswith(("M speed",))]
        # meas lines carry a timing; compare them by shape only
        ma = [NUM.sub("#", x) for x in ca["replies"] if x.startswith("M speed")]
        mb = [NUM.sub("#", norm(x)) for x in cb["replies"] if x.startswith("M speed")]
        if ra == rb and ma == mb:
            kind = "EXACT"
        elif [NUM.sub("#", x) for x in ra] == [NUM.sub("#", x) for x in rb] and ma == mb:
            kind = "SHAPE"
        else:
            kind = "DIFF"
        counts[kind] += 1
        out.append(f"## {kind} `{ca['cmd']}`")
        if kind != "EXACT":
            for x, y in zip(ra + [""] * max(0, len(rb) - len(ra)), rb + [""] * max(0, len(ra) - len(rb))):
                if x != y:
                    out.append(f"- v1.6: `{x}`")
                    out.append(f"- v2:   `{y}`")
    head = f"# v1.6 vs v2 command replies: {counts['EXACT']} exact, {counts['SHAPE']} same shape (numbers differ), {counts['DIFF']} differ\n"
    text = head + "\n".join(out) + "\n"
    print(head)
    for l in out:
        if not l.startswith("## EXACT"):
            print(l)
    if len(sys.argv) > 3:
        open(sys.argv[3], "w", encoding="utf-8").write(text)


if __name__ == "__main__":
    main()
