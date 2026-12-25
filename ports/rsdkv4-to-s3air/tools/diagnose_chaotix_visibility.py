#!/usr/bin/env python3
"""Compare literal RSDKv4 object-Y culling with geometry-space Y culling."""
import argparse
import json
import struct
import zipfile
from pathlib import Path, PurePosixPath

OPTIONAL = ((1,4),(2,1),(4,4),(8,4),(16,1),(32,1),(64,1),(128,1),(256,4),(512,1),(1024,1),(2048,4),(4096,4),(8192,4),(16384,4))
KINDS = {"Block", "Wall", "Ring"}

def trunc_div(n, d):
    q = abs(n) // abs(d)
    return -q if (n < 0) != (d < 0) else q

def sized(data, pos):
    size = data[pos]
    pos += 1
    return data[pos:pos+size].decode("latin1"), pos+size

def stage_names(data):
    pos = 1 + 0x20 * 3
    sfx = data[pos]
    pos += 1
    for _ in range(sfx * 2):
        _, pos = sized(data, pos)
    count = data[pos]
    pos += 1
    names = []
    for _ in range(count):
        value, pos = sized(data, pos)
        names.append(value)
    for _ in range(count):
        _, pos = sized(data, pos)
    if pos != len(data):
        raise ValueError("StageConfig trailing bytes")
    return {i+1: name for i, name in enumerate(names)}

def act_objects(data, names):
    pos = 0
    _, pos = sized(data, pos)
    pos += 5
    width = data[pos]
    pos += 2
    height = data[pos]
    pos += 2
    pos += width * height * 2
    count = struct.unpack_from("<H", data, pos)[0]
    pos += 2
    objects = []
    for index in range(count):
        flags = struct.unpack_from("<H", data, pos)[0]
        kind_id, prop = data[pos+2], data[pos+3]
        x, y = struct.unpack_from("<ii", data, pos+4)
        pos += 12
        for bit, size in OPTIONAL:
            if flags & bit:
                pos += size
        kind = names.get(kind_id, "Unknown")
        if kind in KINDS or kind == "Bonus Stage":
            objects.append({"index": index, "kind": kind, "property": prop, "x": x, "y": y})
    if pos != len(data):
        raise ValueError("Act trailing bytes")
    return objects

def visible(objects, height, layer, flip_y):
    left, right = 0, height // 3
    center = trunc_div((layer + 4) * height, 3)
    counts = {kind: 0 for kind in sorted(KINDS)}
    for obj in objects:
        if obj["kind"] not in KINDS:
            continue
        x, y = obj["x"] >> 16, obj["y"] >> 16
        if flip_y:
            y = -y
        distance = trunc_div(abs(y - center) * 3, height)
        if x >= left and x < right and distance < 6:
            counts[obj["kind"]] += 1
    return {"visible": sum(counts.values()), "by_type": counts}

def analyze(path, stage_hint="ChaotixBonus"):
    with zipfile.ZipFile(path) as archive:
        members = set(archive.namelist())
        prefixes = []
        for name in members:
            p = PurePosixPath(name)
            prefix = str(p.parent) + "/"
            if p.name == "StageConfig.bin" and p.parent.name == stage_hint and prefix+"Act1.bin" in members and prefix+"Act5.bin" in members:
                prefixes.append(prefix)
        if len(prefixes) != 1:
            raise ValueError("Expected one ChaotixBonus stage directory")
        prefix = prefixes[0]
        names = stage_names(archive.read(prefix+"StageConfig.bin"))
        layer = trunc_div(-(8000-380), 6*96)
        acts = {}
        for act in range(1, 6):
            objects = act_objects(archive.read(prefix+f"Act{act}.bin"), names)
            controllers = [o for o in objects if o["kind"] == "Bonus Stage"]
            if len(controllers) != 1:
                raise ValueError(f"Act {act}: expected one Bonus Stage controller")
            height = 2304 if controllers[0]["property"] == 1 else 1536
            acts[str(act)] = {
                "height": height,
                "startup_before_first_update": visible(objects, height, 0, False),
                "literal_source_after_update": visible(objects, height, layer, False),
                "geometry_y_candidate_after_update": visible(objects, height, layer, True),
            }
    return {
        "format": "ChaotixBonus-culling-y-diagnostic-v1",
        "camera": {"world_z": 8000, "player_z_offset": 380, "layer_spacing": 6, "first_updated_layer": layer},
        "finding": "Vertex setup negates object Y, but the culling expression compares positive Y. The geometry-Y alternative is a candidate correction, not yet validated in-game.",
        "acts": acts,
        "limitations": ["Offline object visibility only; no mesh rendering or collision.", "Geometry-Y correction requires original RSDK or on-device parity testing."]
    }

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input_zip")
    parser.add_argument("--out", default="chaotix_culling_y_diagnostic.json")
    args = parser.parse_args()
    report = analyze(args.input_zip)
    Path(args.out).write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("First updated layer:", report["camera"]["first_updated_layer"])
    for act, data in report["acts"].items():
        print("Act", act, "literal", data["literal_source_after_update"]["visible"], "geometry-Y candidate", data["geometry_y_candidate_after_update"]["visible"])
    print("Wrote", args.out)

if __name__ == "__main__":
    main()
