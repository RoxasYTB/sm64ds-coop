"""Compile the enrolled src/ objects as Thumb into build/src_thumb (policy:
rombuild._thumb_ok + config/thumb_arm_keep.txt), with the same isolation inputs
as rombuild. build/src (ARM) is left untouched; fast_mod_build swaps the Thumb
objects in for the relocatable link when COOP_THUMB=1.  Usage: thumb_rebuild.py [-j N]"""
import os, sys, pathlib, shutil
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0, str(pathlib.Path(__file__).parent))
os.environ["COOP_THUMB"] = "1"
import rombuild as RB
REPO = RB.REPO
OUT = REPO / "build" / "src_thumb"
_KW = None
def _init(kw):
    global _KW; _KW = kw
def one(rel):
    k = _KW
    return RB.compile_one(rel, k["vers"], None, k["init_srcs"], k["syms"], build_root=OUT.parent / "src_thumb_root",
                          compiler_only=k["compiler_only"], intact_tus=k["intact_tus"])
def main():
    j = int(sys.argv[sys.argv.index("-j") + 1]) if "-j" in sys.argv else 6
    srcs = RB.enrolled()
    todo = [s for s in srcs if RB._thumb_ok(s, REPO / s)]
    kw = {"vers": RB.versions(), "init_srcs": RB.init_section_sources(), "syms": RB.enrolled_symbols(),
          "compiler_only": RB.compiler_only_policies(srcs), "intact_tus": RB.intact_tu_policies()}
    print(f"thumb: {len(todo)} of {len(srcs)} enrolled sources", flush=True)
    bad = []
    with ProcessPoolExecutor(j, initializer=_init, initargs=(kw,)) as ex:
        for rel, err, how in ex.map(one, todo, chunksize=8):
            if err:
                bad.append(rel); print("!!", rel, err[:300].replace("\n", " "), flush=True)
    root = OUT.parent / "src_thumb_root"
    if OUT.exists(): shutil.rmtree(OUT)
    n = 0
    for rel in todo:
        if rel in bad: continue
        o = root / pathlib.Path(rel).with_suffix(".o")
        if o.exists():
            d = OUT / pathlib.Path(rel).with_suffix(".o").relative_to("src"); d.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(o, d); n += 1
    print(f"thumb: {n} objects in {OUT}, {len(bad)} kept ARM after an error")
if __name__ == "__main__":
    main()
