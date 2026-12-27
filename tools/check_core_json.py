#!/usr/bin/env python3
"""Checks the Pocket core's definition files against Analogue's documented limits
(developer docs, core definition files). The Pocket refuses a core that breaks them
with "error in core setup"."""
import json, sys, os, glob
root = sys.argv[1] if len(sys.argv) > 1 else "core/pocket/dist"
core = glob.glob(os.path.join(root, "Cores", "*"))[0]
errs = []
def lim(what, s, n):
    if len(s) > n: errs.append(f"{what}: '{s}' is {len(s)} characters (max {n})")
def load(name):
    try: return json.load(open(os.path.join(core, name)))
    except Exception as e: errs.append(f"{name}: {e}"); return {}
c = load("core.json").get("core", {})
m = c.get("metadata", {})
if c.get("magic") != "APF_VER_1": errs.append("core.json magic")
if len(m.get("platform_ids", [])) > 4: errs.append(f"platform_ids: {len(m['platform_ids'])} (max 4)")
for k, n in (("shortname", 31), ("description", 63), ("author", 31), ("url", 63), ("version", 31), ("date_release", 10)):
    lim(f"core.json {k}", m.get(k, ""), n)
want = f"{m.get('author', '')}.{m.get('shortname', '')}"
if os.path.basename(core) != want: errs.append(f"core folder '{os.path.basename(core)}' should be '{want}' (author.shortname)")
f = c.get("framework", {})
if f.get("target_product") != "Analogue Pocket": errs.append("target_product")
if f.get("dock", {}).get("supported") is not True: errs.append("dock.supported must be true")
cores = c.get("cores", [])
if not 1 <= len(cores) <= 8: errs.append("cores: 1 to 8")
for x in cores:
    lim("cores name", x.get("name", ""), 15); lim("cores filename", x.get("filename", ""), 15)
    if not os.path.exists(os.path.join(core, x.get("filename", ""))) and "--no-bitstream" not in sys.argv:
        errs.append(f"bitstream {x.get('filename')} missing")
for pid in m.get("platform_ids", []):
    if not os.path.exists(os.path.join(root, "Platforms", pid + ".json")): errs.append(f"Platforms/{pid}.json missing")
d = load("data.json").get("data", {})
slots = d.get("data_slots", [])
if len(slots) > 32: errs.append("more than 32 data slots")
ids = set()
for s in slots:
    lim("data slot name", s.get("name", ""), 15)
    if s.get("id") in ids: errs.append(f"data slot id {s.get('id')} twice")
    ids.add(s.get("id"))
    ex = s.get("extensions", [])
    if len(ex) > 4: errs.append(f"{s['name']}: more than 4 extensions")
    for e in ex: lim("extension", e, 7)
    if "filename" in s: lim("data slot filename", s["filename"], 31)
inp = load("input.json").get("input", {})
ctl = inp.get("controllers", [])
if len(ctl) > 4: errs.append("more than 4 controllers")
keys = {"pad_btn_a", "pad_btn_b", "pad_btn_x", "pad_btn_y", "pad_trig_l", "pad_trig_r", "pad_btn_start", "pad_btn_select"}
for k in ctl:
    if k.get("type") != "default": errs.append("controller type must be default")
    mp = k.get("mappings", [])
    if len(mp) > 8: errs.append("more than 8 mappings")
    for x in mp:
        lim("input name", x.get("name", ""), 19)
        if x.get("key") not in keys: errs.append(f"input key {x.get('key')}")
for name, top in (("video.json", "video"), ("audio.json", "audio"), ("interact.json", "interact"), ("variants.json", "variants"), ("input.json", "input"), ("data.json", "data")):
    if load(name).get(top, {}).get("magic") != "APF_VER_1": errs.append(f"{name} magic")
for e in errs: print("ERROR", e)
print("definition files OK" if not errs else f"{len(errs)} problems")
sys.exit(1 if errs else 0)
