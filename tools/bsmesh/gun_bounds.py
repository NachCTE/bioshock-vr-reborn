"""gun_bounds.py - each first-person gun's box, for gun_geometry.h's `Bounds` rows.

    py tools\\bsmesh\\gun_bounds.py --bsm <Build\\Final\\BakedScripts\\pc\\ShockGame.U> --classes <hkclasses-bs1.json>

For every SkeletalMesh with a skeleton, prints the box that holds every LOD-0 vertex at the
reference pose, in the frame of one bone the mod reads off the drawn gun with the engine's
GetBoneCoords (muzzle::bone_coords): the bone the "muzzle" socket hangs on, or R_grip for a gun with
no muzzle socket (the root, with no R_grip). Also a second bone's origin in that frame (R_grip, or the bone
farthest from it):
the mod scales the box by the drawn distance between the two (hand_contact.cpp). Prints numbers
only; the meshes are game-derived and stay out of the repo.
"""
import argparse
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from vpackage import Package  # noqa: E402
from hkpack import Packfile  # noqa: E402
import hkread  # noqa: E402
import skelmesh  # noqa: E402
from bs2gltf import compose, q_rot  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bsm", required=True)
    ap.add_argument("--classes", required=True)
    a = ap.parse_args()
    pkg = Package(a.bsm)
    classes = hkread.load_classes(a.classes)
    for e in pkg.exports:
        if pkg.class_name(e) != "SkeletalMesh":
            continue
        mesh = skelmesh.parse(pkg, e)
        apws = [x for x in pkg.exports if pkg.class_name(x) == "AnimationPackageWrapper" and x["package"] == e["package"]]
        if not apws or not mesh["lods"] or not mesh["lods"][0]["vertices"]:
            continue
        pf = Packfile(pkg.data(apws[0]))
        (rp, _), = pf.objects("AnimationPackageRoot")
        sk = hkread.read(pf, rp, "AnimationPackageRoot", classes)["m_highBoneSkeleton"].get()
        bones = [b["name"] for b in sk["bones"]]
        low = [b.lower() for b in bones]
        parents, ref = sk["parentIndices"], sk["referencePose"]
        world = [None] * len(bones)
        for i in range(len(bones)):
            loc = (tuple(ref[i]["t"]), tuple(ref[i]["q"]), tuple(ref[i]["s"]))
            world[i] = loc if parents[i] < 0 else compose(world[parents[i]], loc)
        grip = low.index("r_grip") if "r_grip" in low else parents.index(-1)  # the shotgun has no R_grip: its root
        sock = [s for s in mesh["sockets"] if s["name"].lower() == "muzzle" and s["bone"].lower() in low]
        f = low.index(sock[0]["bone"].lower()) if sock else grip
        ft, fq, _ = world[f]
        inv = (-fq[0], -fq[1], -fq[2], fq[3])

        def local(p):
            return q_rot(inv, (p[0] - ft[0], p[1] - ft[1], p[2] - ft[2]))

        # The scale reference: R_grip; on a gun whose muzzle hangs on R_grip's place (the shotgun's root) the muzzle
        # itself, rigid on that bone (its other bones, the pump and the shell, move); with neither, the bone
        # farthest from the frame's (the crossbow's limb).
        if f != grip:
            ref, r = bones[grip], local(world[grip][0])
        elif sock:
            ref, r = "muzzle", tuple(sock[0]["matrix"][0:3])
        else:
            far = max(range(len(bones)), key=lambda i: math.dist(world[i][0], ft))
            ref, r = bones[far], local(world[far][0])
        pts = [local(v["pos"]) for v in mesh["lods"][0]["vertices"]]
        lo = [min(p[k] for p in pts) for k in range(3)]
        hi = [max(p[k] for p in pts) for k in range(3)]
        print('%-24s {"%s", "%s", {%.1ff, %.1ff, %.1ff}, {%.1ff, %.1ff, %.1ff}, {%.1ff, %.1ff, %.1ff}},'
              % (e["name"], bones[f], ref, *lo, *hi, *r))
    return 0


if __name__ == "__main__":
    sys.exit(main())
