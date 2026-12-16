"""Section-aware edits of a melonDS.toml: melontoml.py FILE Section.Key=value ..."""
import sys
p = sys.argv[1]; want = {}
for a in sys.argv[2:]:
    k, v = a.split("=", 1); sec, key = k.rsplit(".", 1); want[(sec, key)] = v
L = open(p).read().split("\n"); sec = ""
for i, l in enumerate(L):
    if l.startswith("["): sec = l.strip("[]")
    elif " = " in l and (sec, l.split(" = ")[0]) in want: L[i] = "%s = %s" % (l.split(" = ")[0], want[(sec, l.split(" = ")[0])])
open(p, "w").write("\n".join(L))
