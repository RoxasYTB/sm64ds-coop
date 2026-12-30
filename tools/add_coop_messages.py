#!/usr/bin/env python3
"""Append the co-op lobby messages to the five western message banks.

Messages 711 (host waiting) and 712 (guest searching) are added after the
retail 711 entries. Idempotent: the retail bank is read from
extracted/originals/ (backed up on first run) and rebuilt every time.
Ids must match COOP_MSG_HOST / COOP_MSG_GUEST in include/coop.h.
"""
import os, pathlib, shutil, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import message_bank as MB

REPO = pathlib.Path(__file__).resolve().parent.parent
DIR = REPO / "extracted/dsd/files/data/message"
ORIG = REPO / "extracted/originals/data/message"

TEXT = {  # shown in game when the link to the other console is lost
    "eng": ["Partner disconnected...\nPress A to go on\nplaying alone.",
            "Host disconnected...\nPress A to go back\nto the title screen."],
    "frn": ["Ton ami est déconnecté.\nAppuie sur A pour\ncontinuer seul.",
            "L'hôte est déconnecté.\nAppuie sur A pour\nrevenir à l'écran titre."],
}

START_Q = {"eng": "Start the game?", "frn": "Lancer la partie ?", "gmn": "Spiel starten?",
           "itl": "Avviare la partita?", "spn": "¿Empezar la partida?"}

HEROES = ("Mario", "Luigi", "Wario")
# Peach's "...and it's all thanks to you!" (15) to them all with two heroes or more (coop_world/w_fin.inc), over a
# line never shown (11, empty in French); "grâce à toi" in French only, the others' fit them all ("euer", "vostro"...)
THANKS = 11
TO_ALL = {"frn": "... et ceci grâce à vous!"}
# with one hero, to him alone: the same (21, a line never shown), then the game's own lines for a Yoshi alone, never shown
# (8 to 10: "We have to do something special for you...", "Listen...", "Let's bake a delicious cake..."), where they are
# empty, in English or name Yoshi
TO_ONE = {
    "eng": {21: "...and it's all thanks to you!"},
    "frn": {21: "... et ceci grâce à toi!", 8: "Tu mérites une récompense... ", 9: "Alors...", 10: "préparons un délicieux gâteau... "},
    "gmn": {21: "...und das ist allein dein Verdienst!", 10: "lass uns einen leckeren Kuchen backen..."},
    "itl": {21: "... grazie al tuo aiuto!", 8: "Dobbiamo farti un regalo...", 9: "Che ne dici...", 10: "di una deliziosa torta?"},
    "spn": {21: "... ¡y todo gracias a ti!"},
}

def main():
    ORIG.mkdir(parents=True, exist_ok=True)
    for lang in ["eng", "frn", "gmn", "itl", "spn"]:
        name = f"msg_data_{lang}.bin"
        if not (ORIG / name).exists():
            shutil.copy2(DIR / name, ORIG / name)
        raw = (ORIG / name).read_bytes()
        doc = MB.parse_bank(raw, name)
        msgs = doc["messages"]
        assert len(msgs) == 711, len(msgs)
        msgs[680]["text"] = START_Q[lang]  # was "Practice alone?": the lobby's start prompt
        for k, hero in enumerate(HEROES):  # the ending with several players: Peach says each one's name, as "Yoshi!" in the
            # game (coop_world/w_fin.inc); over lines never shown
            msgs[5 + k] = dict(msgs[4], index=5 + k, text=msgs[4]["text"].replace("Yoshi", hero))
        msgs[THANKS] = dict(msgs[15], index=THANKS, text=TO_ALL.get(lang, msgs[15]["text"]))
        for k, t in TO_ONE[lang].items():
            msgs[k] = dict(msgs[15], index=k, text=t)
        for t in TEXT.get(lang, TEXT["eng"]):
            msgs.append({"index": len(msgs), "info_hex": "96000300", "text": t})
        inf = bytearray.fromhex(doc["inf_header_hex"])
        inf[8:10] = len(msgs).to_bytes(2, "little")
        doc["inf_header_hex"] = inf.hex()
        out = MB.build_bank(doc)
        back = MB.parse_bank(out, name)["messages"]
        assert back[680]["text"] == START_Q[lang]
        assert [m["text"].strip("¡!") for m in back[5:8]] == list(HEROES), back[5:8]
        assert all(back[k]["text"] == t for k, t in TO_ONE[lang].items())
        assert back[THANKS]["text"] == TO_ALL.get(lang, back[15]["text"]) and back[THANKS]["info_hex"] == back[15]["info_hex"]
        assert [m["text"] for m in back[-2:]] == [m["text"] for m in msgs[-2:]], back[-2:]
        dst = DIR / name
        if dst.is_file() and dst.read_bytes() == out:
            continue  # (its mtime kept: the build stays incremental)
        tmp = dst.with_name(name + ".part")
        tmp.write_bytes(out)
        os.replace(tmp, dst)  # (a new file: the ROM stage hard-links these)
        print(name, len(raw), "->", len(out), "written")

main()
