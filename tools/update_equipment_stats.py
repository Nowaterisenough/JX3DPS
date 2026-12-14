"""Refresh the desktop catalogue's numeric fields from Generator assets/json.

The checked-in list supplies display labels, item order and the season filter.
Use the revision linked in docs/season50_runtime.md. No network or Qt required.
"""

import argparse
import json
import re
import zlib
from pathlib import Path


# Only include the active weapons implemented by the season 50 school modules.
LEGENDARY_NAMES = set("""
天羊盏 龙影蔷微 穹霄待游 一隙见瀚 鉴魄证身 葛天八阕 孤游万里 悬翎在握 志介 边魂不寐
圣火渡 青龙映夜 回霆 承瞑愿 冽心 寒崖听籁 赤瞳照业 寒锋凌日 烂柯 万骨回澜 京江北誓 烛钧 绝翳曜明
""".split())


def legendary(source):
    def label(raw):
        return re.search(r'text="([^"]+)"', raw["desc"])[1].replace("{}", str(raw["value"]))

    return {
        "id": "weapons_" + str(source["id"]),
        **{k: source[k] for k in ("name", "school", "kind", "level", "icon_id")},
        "type": "武器", "quality": 5, "legendary": True, "max_refine": 8,
        "attributes": [
            {"type": attr["attr"], "label": label(attr), "color": color}
            for group, color in (("base", "white"), ("magic", "green"))
            for attr in source[group] if attr["desc"] and isinstance(attr["value"], int)
        ],
        "diamonds": [label(hole) for hole in source["embed"]],
    }


def sword_pair(weapon, weapons):
    """The season table gives each light sword an adjacent heavy counterpart."""
    first = weapon["id"] - (1 if weapon["position"] == "big_sword" else 0)
    pair = {}
    for key, row, position in (("light", weapons[str(first)], "primary_weapon"),
                               ("heavy", weapons[str(first + 1)], "big_sword")):
        values = {a["attr"]: a["value"] for a in row["base"]}
        if row["position"] != position or row["school"] != "藏剑" or row["level"] != weapon["level"]:
            raise ValueError(f"Invalid sword pair for {first}")
        pair[key] = {"id": row["id"], "name": row["name"], "icon": row["icon_id"],
                     "damage": values["atMeleeWeaponDamageBase"] + values["atMeleeWeaponDamageRand"] // 2}
    def stats(row):
        return [(a["attr"], a["value"]) for a in row["magic"] + row["embed"] if isinstance(a["value"], int)]
    if stats(weapons[str(first)]) != stats(weapons[str(first + 1)]):
        raise ValueError(f"Different stats on sword pair {first}")
    return pair


def merge(item, source):
    if (item["name"], item["max_refine"]) != (source["name"], source["max_strength"]):
        raise ValueError(f"Unexpected item revision: {item['id']}")
    attrs = [a for a in source["base"] + source["magic"] if a["desc"]]
    # Legendary active skills and passives are tied to their school and tier.
    if item.get("legendary"):
        attrs = [a for a in attrs if isinstance(a["value"], int)]
    if source.get("skill") == [38578, 36]:
        item["use"] = "风·灭虚"
    if len(attrs) != len(item["attributes"]) or len(source["embed"]) != len(item["diamonds"]):
        raise ValueError(f"Attribute or socket count changed: {item['id']}")
    for attr, raw in zip(item["attributes"], attrs):
        if attr["type"] != raw["attr"]:
            raise ValueError(f"Attribute order changed: {item['id']}")
        key = "event" if raw["attr_type"] == "event" else "value"
        attr[key] = raw["value"]
    item.pop("weapon_rand", None)
    for attr in source["base"]:
        if attr["attr"] == "atMeleeWeaponDamageRand":
            item["weapon_rand"] = attr["value"]
    for index, raw in enumerate(source["embed"]):
        hole = item["diamonds"][index]
        label = hole if isinstance(hole, str) else hole["label"]
        item["diamonds"][index] = {"type": raw["attr"], "value": raw["value"], "label": label}
    if "set" in item:
        group = item["set"]
        group.pop("bonuses", None)
        group.pop("recipe_pieces", None)
        group.pop("id", None)
        for threshold, attrs in source["sets"].items():
            stats = [
                {"type": a["attr"], "value": a["value"]}
                for a in attrs if a["attr_type"] not in ("recipe", "event", "")
            ]
            if stats:
                group.setdefault("bonuses", {})[threshold] = stats
            if any(a["attr_type"] == "recipe" for a in attrs):
                group["recipe_pieces"] = int(threshold)
        group["id"] = source["set_id"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path, help="Generator/assets/json directory")
    default = Path(__file__).resolve().parents[1] / "apps/desktop/data/equipment50.z"
    parser.add_argument("--catalog", type=Path, default=default)
    args = parser.parse_args()
    items = json.loads(zlib.decompress(args.catalog.read_bytes()[4:]))
    tables = {k: json.loads((args.assets / f"{k}.json").read_bytes()) for k in ("armors", "trinkets", "weapons")}
    items = [i for i in items if not i.get("legendary")]
    weapons = [legendary(w) for w in tables["weapons"].values()
               if w["name"] in LEGENDARY_NAMES and w["max_strength"] == 8
               and w["level"] in (960, 1030, 1110, 1170, 1240)]
    if len(weapons) != 5 * len(LEGENDARY_NAMES):
        raise ValueError("Unexpected number of legendary weapon tiers")
    for w in weapons:
        index = next((j for j, i in enumerate(items) if i["type"] == "武器" and i["level"] < w["level"]), len(items))
        items.insert(index, w)
    for item in items:
        table, key = item["id"].split("_")
        source = tables[table][key]
        merge(item, source)
        if table == "weapons" and source["school"] == "藏剑":
            item["swords"] = sword_pair(source, tables[table])
    data = json.dumps(items, ensure_ascii=False, separators=(",", ":")).encode()
    # qCompress prefixes the zlib stream with the uncompressed size in big-endian order.
    args.catalog.write_bytes(len(data).to_bytes(4, "big") + zlib.compress(data, 9))


if __name__ == "__main__":
    main()
