#!/usr/bin/env python3
"""Relevé des volants (jantes) montés sur la base Simagic, pour un réglage des touches par volant.

Base branchée en USB sur le PC, SimPro Manager fermé :
  firmware/.venv/Scripts/python.exe host-tools/rim_probe.py        relevé complet
  firmware/.venv/Scripts/python.exe host-tools/rim_probe.py --id   identifiant du volant monté

Lecture seule : rapports d'entrée, réglages 0x81 (lus par le pilote Linux simagic-ff) et état
0x23, dont l'octet 10 serait l'identifiant du volant (projet goodgoodmaybebad/hid-center). Rien n'est écrit dans la base. Résultat : logs/rims-<date>.json
"""
import datetime
import json
import os
import sys
import time

BASES = [(0x3670, 0x0502), (0x3670, 0x0501), (0x3670, 0x0500), (0x0483, 0x0522)]
# Rapport 1, octet d'identifiant compris : direction, 6 axes et hat = octets 1 à 12 (bits 0-91).
BTN_OFS = [92 + i for i in range(116)] + [392 + i for i in range(12)]
HAT_OFS = 88
REST_SECONDS = 5.0
PRESS_TIMEOUT = 20.0
HOLD_BELOW_MS = 60

CONTROLS = [
    ("PS", "PS"), ("CROSS", "Croix (valider)"), ("CIRCLE", "Rond (retour)"),
    ("TRIANGLE", "Triangle"), ("SQUARE", "Carré"),
    ("R1", "R1, palette droite"), ("L1", "L1, palette gauche"),
    ("OPTIONS", "Options / Start (pause)"), ("SHARE", "Share"),
    ("DPAD_UP", "Croix directionnelle HAUT"), ("DPAD_RIGHT", "Croix directionnelle DROITE"),
    ("DPAD_DOWN", "Croix directionnelle BAS"), ("DPAD_LEFT", "Croix directionnelle GAUCHE"),
    ("L2", "L2"), ("R2", "R2"), ("L3", "L3"), ("R3", "R3"),
    ("DIAL_UP", "Molette + (dial)"), ("DIAL_DOWN", "Molette - (dial)"),
    ("PLUS", "Plus"), ("MINUS", "Moins"),
]


def bit(r, ofs):
    i = 1 + ofs // 8
    return i < len(r) and (r[i] >> (ofs % 8)) & 1


def buttons(r):
    return {n + 1 for n, o in enumerate(BTN_OFS) if bit(r, o)}


def hat(r):
    v = sum(bit(r, HAT_OFS + k) << k for k in range(4))
    return v if v <= 3 else None


def open_base():
    import hid
    for vid, pid in BASES:
        found = [d for d in hid.enumerate(vid, pid) if d["usage_page"] == 0x01 and d["usage"] in (0x04, 0x05, 0x08)]
        if found:
            dev = hid.device()
            dev.open_path(found[0]["path"])
            dev.set_nonblocking(True)
            return dev, "%04X:%04X" % (vid, pid)
    return None, None


def usb_list():
    """Périphériques HID Simagic visibles (sans numéro de série)."""
    import hid
    return sorted({"%04X:%04X itf%d %04X:%04X %s" % (d["vendor_id"], d["product_id"], d["interface_number"],
        d["usage_page"], d["usage"], d["product_string"]) for d in hid.enumerate() if d["vendor_id"] in (0x3670, 0x0483)})


def read_rim_id(dev):
    """(identifiant ou None, réponse 0x23 en hexadécimal ou message d'erreur)."""
    try:
        d = bytes(dev.get_feature_report(0x23, 64))
    except (OSError, ValueError) as ex:
        return None, str(ex)
    return (d[10] if len(d) >= 18 and d[0] == 0x23 else None), d.hex()


def drain(dev):
    while dev.read(64):
        pass


def rest_sample(dev, seconds=REST_SECONDS):
    """Octets restés constants pendant la mesure, par rapport d'entrée, et réglages 0x81."""
    first, const, count = {}, {}, {}
    drain(dev)
    end = time.time() + seconds
    while time.time() < end:
        r = bytes(dev.read(64))
        if not r:
            time.sleep(0.001)
            continue
        rid = r[0]
        count[rid] = count.get(rid, 0) + 1
        if rid not in first:
            first[rid], const[rid] = r, set(range(len(r)))
        else:
            const[rid] = {i for i in const[rid] if i < len(r) and r[i] == first[rid][i]}
    out = {"reports": {str(k): {"count": count[k], "first": first[k].hex(), "constant_bytes": sorted(const[k])}
                       for k in first}}
    try:
        out["feature_81"] = bytes(dev.get_feature_report(0x81, 64)).hex()
    except (OSError, ValueError) as ex:
        out["feature_81_error"] = str(ex)
    out["rim_id"], out["status_23"] = read_rim_id(dev)
    return out


def signature(sample):
    """{(source, octet): valeur}, sans direction, axes ni hat."""
    sig = {}
    for rid, rep in sample["reports"].items():
        data = bytes.fromhex(rep["first"])
        for i in rep["constant_bytes"]:
            if rid == "1" and i <= 12:
                continue
            sig[("rapport %s" % rid, i)] = data[i]
    for i, v in enumerate(bytes.fromhex(sample.get("feature_81", ""))):
        sig[("réglages 0x81", i)] = v
    return sig


def candidates(first, other, again):
    """Octets identiques pour le même volant avant et après, mais différents pour l'autre."""
    a, b, c = signature(first), signature(other), signature(again)
    return [(k, a[k], b[k]) for k in sorted(a) if k in b and k in c and a[k] == c[k] and a[k] != b[k]]


def skip_pressed():
    if os.name != "nt":
        return False
    import msvcrt
    hit = False
    while msvcrt.kbhit():
        hit = msvcrt.getwch() in "\r\n" or hit
    return hit


def capture_press(dev):
    drain(dev)
    base, pressed, t0 = None, None, 0.0
    end = time.time() + PRESS_TIMEOUT
    while time.time() < end:
        if skip_pressed():
            return None
        r = bytes(dev.read(64))
        if not r:
            time.sleep(0.001)
            continue
        if r[0] != 1:
            continue
        now = (buttons(r), hat(r))
        if base is None:
            base = now
            continue
        if pressed is None:
            new = now[0] - base[0]
            if new or (now[1] is not None and now[1] != base[1]):
                pressed, t0 = {"buttons": sorted(new), "hat": now[1]}, time.time()
        elif not (now[0] - base[0]) and now[1] == base[1]:
            pressed["ms"] = round((time.time() - t0) * 1000)
            return pressed
        else:
            pressed["buttons"] = sorted(set(pressed["buttons"]) | (now[0] - base[0]))
    if pressed:
        pressed["ms"] = None
    return pressed


def capture_map(dev):
    print("\nPour chaque fonction, actionnez UNE fois la commande voulue, puis relâchez.")
    print("Touche Entrée du clavier = passer.\n")
    out = {}
    for key, label in CONTROLS:
        print("  %-32s " % label, end="", flush=True)
        p = capture_press(dev)
        if p is None:
            print("passé")
            continue
        out[key] = p
        print("bouton %s%s, %s ms" % (p["buttons"] or "-", "" if p["hat"] is None else ", hat %d" % p["hat"], p["ms"]))
    return out


def config_block(m):
    lines = []
    for key, p in m.items():
        hold = 50 if p["ms"] is not None and p["ms"] < HOLD_BELOW_MS and not key.startswith("DPAD") else 0
        if len(p["buttons"]) == 1:
            lines.append("    { %d, WHEEL_BTN_%s, %d }," % (p["buttons"][0], key, hold))
        else:
            lines.append("    // %s : à vérifier, %s" % (key, p))
    return "\n".join(lines)


def wait_base(text):
    while True:
        input("\n%s, attendez 5 secondes, lâchez tout, puis Entrée. " % text)
        dev, ident = open_base()
        if dev:
            return dev, ident
        print("Base introuvable : est-elle allumée et branchée au PC ?")


def measure(text, name, with_map):
    dev, ident = wait_base(text)
    try:
        print("Mesure au repos, 5 secondes...")
        s = {"name": name, "base": ident, "usb": usb_list(), "rest": rest_sample(dev)}
        if "1" not in s["rest"]["reports"]:
            print("ATTENTION : aucun rapport de la base. SimPro Manager est-il fermé ?")
        print("Identifiant du volant : %s" % s["rest"]["rim_id"])
        if with_map:
            s["map"] = capture_map(dev)
        return s
    finally:
        dev.close()


def id_only():
    dev, ident = open_base()
    if not dev:
        print("Base introuvable : est-elle allumée et branchée au PC ?")
        return 1
    try:
        rim, raw = read_rim_id(dev)
    finally:
        dev.close()
    print("Base %s, identifiant du volant : %s (6 = GT Neo)\nRéponse complète : %s" % (ident, rim, raw))
    return 0


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    logs = os.path.join(here, "..", "logs")
    os.makedirs(logs, exist_ok=True)
    path = os.path.normpath(os.path.join(logs, "rims-%s.json" % datetime.datetime.now().strftime("%Y%m%d-%H%M%S")))
    data = []

    def add(sample):
        data.append(sample)
        with open(path, "w", encoding="utf-8") as f:
            json.dump(data, f, ensure_ascii=False, indent=1)

    add(measure("1/3  Montez le GT Neo", "GT Neo", False))
    add(measure("2/3  Montez le volant 330", "330", True))
    add(measure("3/3  Remontez le GT Neo", "GT Neo", False))

    found = candidates(data[0]["rest"], data[1]["rest"], data[2]["rest"])
    print("\nIdentifiants lus : " + ", ".join("%s = %s" % (d["name"], d["rest"]["rim_id"]) for d in data))
    print("\nOctets qui changent avec le volant : %d" % len(found))
    for (src, i), a, b in found:
        print("  %s, octet %d : GT Neo %02x, 330 %02x" % (src, i, a, b))
    if data[1]["map"]:
        print("\nTouches du 330 :\n" + config_block(data[1]["map"]))
    print("\nEnregistré : %s" % path)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(id_only() if "--id" in sys.argv[1:] else main())
    except KeyboardInterrupt:
        print("\nInterrompu. Les étapes terminées sont enregistrées dans logs/.")
        sys.exit(1)
