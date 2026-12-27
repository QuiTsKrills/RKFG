"""RKFG – a lámpás tesztjelenet. Copyright (C) 2026 Mihawk, MIT."""
import json,shutil
import numpy as np
from pathlib import Path
KHRONOS = "https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/f36bfdabd1031c3cf6689a50570b8cdf3678b49c/Models/"
LANTERN = {name: (KHRONOS + "Lantern/glTF/" + name, h) for name, h in (
    ("Lantern.gltf", "2106fea76c458caf43078c34ae7da7016cedd1f22e6f4badf94590be590f53d6"), ("Lantern.bin", "ef0e2e89e4b14ff9035b43867a16dc3218569b29363ccb16b283b86f1dc50eb0"),
    ("Lantern_baseColor.png", "a2d6aa660f0b9ce46b3863e955248454e73be96063218b799af9f750e0f7be71"), ("Lantern_roughnessMetallic.png", "01b8105756fd86f13e66602f85ee03e7e5daf22a8531f32bef8bbe678cf38cf6"),
    ("Lantern_normal.png", "3318a4d3bef8be53c192d87b7401145493774126c54a22e50e1269f9476065fa"), ("Lantern_emissive.png", "eafa6390501d537f5bbcf92c64ad1c39d2493aef4508e9cc9d537771efe8bad7"))}


def node_matrix(node):
    if "matrix" in node:
        return np.array(node["matrix"], np.float64).reshape(4, 4).T
    t = np.eye(4); t[:3, 3] = node.get("translation", [0, 0, 0])
    x, y, z, w = node.get("rotation", [0, 0, 0, 1])
    r = np.eye(4)
    r[:3, :3] = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                 [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                 [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    sc = np.diag(list(node.get("scale", [1, 1, 1])) + [1])
    return t @ r @ sc


def world_bounds(gltf):
    """The scene's bounding box: each mesh's POSITION min and max through its nodes' transforms."""
    lo, hi = np.full(3, np.inf), np.full(3, -np.inf)
    def visit(index, parent):
        node = gltf["nodes"][index]
        m = parent @ node_matrix(node)
        nonlocal lo, hi
        if "mesh" in node:
            for p in gltf["meshes"][node["mesh"]]["primitives"]:
                a = gltf["accessors"][p["attributes"]["POSITION"]]
                for corner in np.array(np.meshgrid(*zip(a["min"], a["max"]))).T.reshape(-1, 3):
                    w = m @ np.append(corner, 1)
                    lo, hi = np.minimum(lo, w[:3]), np.maximum(hi, w[:3])
        for child in node.get("children", []):
            visit(child, m)
    for root in gltf["scenes"][gltf.get("scene", 0)]["nodes"]:
        visit(root, np.eye(4))
    return lo, hi


def gen_lantern(out, download):
    folder = out / "models/ps5/lantern"
    folder.mkdir(parents=True, exist_ok=True)
    gltf = json.loads(Path(download(*LANTERN["Lantern.gltf"])).read_text())
    for name in [b["uri"] for b in gltf["buffers"]] + [i["uri"] for i in gltf.get("images", [])]:
        shutil.copyfile(download(*LANTERN[name]), folder / name)
    scene = gltf["scenes"][gltf.get("scene", 0)]
    roots = list(scene["nodes"])
    lo, hi = world_bounds(gltf)
    center = (lo + hi) / 2
    scale = 1.6 / (hi[1] - lo[1])
    gltf["nodes"].append({"name":"ps5_place","children":roots,"scale":[scale]*3,
        "rotation":[0.,0.,0.,1.],"translation":[float(-x*scale) for x in center]})
    scene["nodes"]=[len(gltf["nodes"])-1]
    (folder/"lantern_starter.gltf").write_text(json.dumps(gltf,indent=1)+"\n")

def build(name, out_dir, download):
    """Run the generator `name` into out_dir, unless it ran already with this
    version of this file (a stamp records the file's hash)."""
    import hashlib
    out_dir = Path(out_dir)
    version = hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
    stamp = out_dir / ".stamps" / name
    if stamp.is_file() and stamp.read_text() == version:
        return
    print(f"generate {name}")
    gen_lantern(out_dir, download)
    stamp.parent.mkdir(parents=True, exist_ok=True)
    stamp.write_text(version)
