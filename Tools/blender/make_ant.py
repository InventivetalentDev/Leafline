"""Leafline: leafcutter worker ant generator (Blender 5.x).

Run inside Blender (Scripting tab, or exec() it), or headless:
  blender --background --factory-startup --python Tools/blender/make_ant.py
It clears the scene, builds the ant as ONE mesh object, renders two previews, saves
Art/Blender/<stem>.blend and exports Art/Blender/<MESH_NAME>.fbx.  Everything is procedural;
no textures, no rig.

Meshes from this script:
  SM_Ant2  MESH_NAME "SM_Ant",  ANTENNA_REACH 1.0 (files Ant.blend, SM_Ant.fbx, ant_preview_*; imported as SM_Ant2)
  SM_Ant3  MESH_NAME "SM_Ant3", ANTENNA_REACH 1.8 (files Ant3.blend, SM_Ant3.fbx, ant3_preview_*): the same ant with
           antennae 1.8 times as long beyond the elbow (5.1 -> 7.5 cm), so the idle animation can tap the bark.
           Everything else (scale, legs, head, UVs, mandible attach point) is identical.

Coordinates: metres, +X forward, +Z up, +Y is the ant's LEFT, origin on the ground
under the middle of the thorax, feet at Z = 0.  Total length is scaled to BODY_LENGTH.

UV channels (all per-vertex values, see Art/Blender/README.md):
  UV0  U leg group (0 body, 0.25 tripod A, 0.75 tripod B)   V distance along leg 0..1
  UV1  U part id (0 body, .2 head, .4 antennae, .6 mandibles, .8 legs)   V side 0 L / 1 R
  UV2  U leg pair (0 front, .5 middle, 1 rear)               V 0

Idle check: with CHECK_DIR (or the environment variable ANT_CHECK_DIR) set, the idle poses of M_Ant3's AntIdle node
(Tools/materials/ant_idle.hlsl, whose constants idle_offset() reads from that file) are applied to the mesh and rendered
there.  ANT_EXPORT=0 skips the previews, the .blend and the FBX (for check runs).
"""
import math
import os
import re

import bmesh
import bpy
from mathutils import Matrix, Vector

# ---------------------------------------------------------------- parameters
BODY_LENGTH = 0.20          # metres, gaster tip to the club tip of the SM_Ant2 antennae (LENGTH_REF_FRONT)
JOINT_RES = (10, 6)         # joint balls
SIDES = 8                   # ring resolution of tubes
SPHERE_U, SPHERE_V = 16, 10  # ellipsoid resolution
MESH_NAME = "SM_Ant3"       # "SM_Ant" with ANTENNA_REACH 1.0 rebuilds SM_Ant2 (see the docstring)
ANTENNA_REACH = 1.8         # length of each antenna beyond the elbow (funiculus and club) relative to SM_Ant2
# The ant is scaled to BODY_LENGTH between the gaster tip and this x (raw units): the club tip of the SM_Ant2 antennae
# (club centre 0.121 + radius 0.0027), so longer antennae do not shrink the ant.
LENGTH_REF_FRONT = 0.121 + 0.0027
RENDER_PREVIEWS = True
EXPORT = os.environ.get("ANT_EXPORT", "1") != "0"
CHECK_DIR = os.environ.get("ANT_CHECK_DIR") or None   # folder for the idle pose renders (idle_offset), or None

try:
    _ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
except NameError:  # executed via exec() without __file__
    _ROOT = "D:/UnrealProjects/AntTreeGame"
OUT_DIR = os.path.join(_ROOT, "Art", "Blender")
FILE_STEM = "Ant" if MESH_NAME == "SM_Ant" else MESH_NAME.replace("SM_", "")   # Ant / Ant3
IDLE_HLSL = os.path.join(_ROOT, "Tools", "materials", "ant_idle.hlsl")

# part ids (UV1.u)
P_BODY, P_HEAD, P_ANT, P_MAND, P_LEG = 0.0, 0.2, 0.4, 0.6, 0.8

# Leg joints for the left side (+Y): hip, knee, ankle, foot.  Neutral mid-stride pose.
LEGS = {
    0: [(0.024, 0.010, 0.042), (0.046, 0.036, 0.068), (0.062, 0.050, 0.026), (0.067, 0.055, 0.0020)],
    1: [(0.000, 0.011, 0.041), (0.004, 0.042, 0.070), (0.010, 0.062, 0.027), (0.012, 0.068, 0.0020)],
    2: [(-0.022, 0.010, 0.042), (-0.036, 0.040, 0.068), (-0.054, 0.056, 0.026), (-0.059, 0.062, 0.0020)],
}
LEG_RADII = [0.0060, 0.0052, 0.0040, 0.0024]
PAIR_U = {0: 0.0, 1: 0.5, 2: 1.0}

# ---------------------------------------------------------------- mesh helpers
bm = None
attrs = {}  # BMVert -> (uv0, uv1, uv2)


def new_vert(p, uv0, uv1, uv2):
    v = bm.verts.new(p)
    attrs[v] = (uv0, uv1, uv2)
    return v


def rot_y(vec, ang):
    c, s = math.cos(ang), math.sin(ang)
    return Vector((c * vec.x + s * vec.z, vec.y, -s * vec.x + c * vec.z))


def ellipsoid(center, radii, uv, pitch=0.0, deform=None, res=None):
    """Closed ellipsoid. pitch rotates about Y (positive tips the front down)."""
    SU, SV = res or (SPHERE_U, SPHERE_V)
    c = Vector(center)
    rings = []

    def place(u):
        # u: unit-sphere point
        if deform:
            u = deform(u)
        q = Vector((u.x * radii[0], u.y * radii[1], u.z * radii[2]))
        return c + rot_y(q, pitch)

    top = new_vert(place(Vector((0, 0, 1))), *uv)
    bot = new_vert(place(Vector((0, 0, -1))), *uv)
    for j in range(1, SV):
        th = math.pi * j / SV
        ring = []
        for i in range(SU):
            ph = 2 * math.pi * i / SU
            u = Vector((math.sin(th) * math.cos(ph), math.sin(th) * math.sin(ph), math.cos(th)))
            ring.append(new_vert(place(u), *uv))
        rings.append(ring)
    n = SU
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((top, rings[0][j], rings[0][i]))
        bm.faces.new((bot, rings[-1][i], rings[-1][j]))
    for r in range(len(rings) - 1):
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((rings[r][i], rings[r][j], rings[r + 1][j], rings[r + 1][i]))


def basis(d):
    d = d.normalized()
    ref = Vector((0, 0, 1)) if abs(d.z) < 0.9 else Vector((1, 0, 0))
    u = d.cross(ref).normalized()
    w = d.cross(u).normalized()
    return u, w


def tube(p0, p1, r0, r1, uv_a, uv_b, apex=False):
    """Tapered cylinder from p0 to p1. uv_a/uv_b are the (uv0,uv1,uv2) triples at each end.
    apex=True closes the p1 end to a point (cone)."""
    p0, p1 = Vector(p0), Vector(p1)
    u, w = basis(p1 - p0)
    r_a, r_b = [], []
    for i in range(SIDES):
        a = 2 * math.pi * i / SIDES
        off = u * math.cos(a) + w * math.sin(a)
        r_a.append(new_vert(p0 + off * r0, *uv_a))
        if not apex:
            r_b.append(new_vert(p1 + off * r1, *uv_b))
    if apex:
        tip = new_vert(p1, *uv_b)
        for i in range(SIDES):
            j = (i + 1) % SIDES
            bm.faces.new((r_a[i], r_a[j], tip))
    else:
        for i in range(SIDES):
            j = (i + 1) % SIDES
            bm.faces.new((r_a[i], r_a[j], r_b[j], r_b[i]))
    # flat cap on the start end (hidden inside a joint ball or the body)
    c = new_vert(p0, *uv_a)
    for i in range(SIDES):
        j = (i + 1) % SIDES
        bm.faces.new((c, r_a[j], r_a[i]))
    if not apex:
        c2 = new_vert(p1, *uv_b)
        for i in range(SIDES):
            j = (i + 1) % SIDES
            bm.faces.new((c2, r_b[i], r_b[j]))


def chain(points, radii, uvs, ball_scale=1.0):
    """Tubes between successive points with a ball on every joint (rounded, capped ends)."""
    for k in range(len(points) - 1):
        tube(points[k], points[k + 1], radii[k], radii[k + 1], uvs[k], uvs[k + 1])
    for k in range(len(points)):
        r = radii[k] * ball_scale
        ellipsoid(points[k], (r, r, r), uvs[k], res=JOINT_RES)


# ---------------------------------------------------------------- body parts
def heart(u):
    """Heart-shaped head: narrow toward the front (+X), wide and notched at the back."""
    x, y, z = u.x, u.y, u.z
    width = 0.80 + 0.32 * (-x)
    y *= max(width, 0.45)
    if x < 0:
        x += 0.30 * (-x) * math.exp(-((u.y / 0.38) ** 2))  # rear notch
    return Vector((x, y, z))


def uvset(u0, v0, part, side, pair=0.0):
    return ((u0, v0), (part, side), (pair, 0.0))


def build():
    # head ---------------------------------------------------------------
    ellipsoid((0.070, 0, 0.054), (0.024, 0.021, 0.019), uvset(0, 0, P_HEAD, 0), pitch=0.12, deform=heart)
    # thorax: neck, pronotum + mesonotum/propodeum, narrow two-segment waist, gaster
    b = uvset(0, 0, P_BODY, 0)
    ellipsoid((0.017, 0, 0.054), (0.018, 0.015, 0.016), b)
    ellipsoid((-0.010, 0, 0.053), (0.022, 0.012, 0.014), b)
    # neck: the pronotum ends at x 0.035 and the notched back of the head at 0.050..0.053, so without it the head
    # floated in front of the thorax (owner's playtest, 13 Nov). Both ends are buried; nothing else moves, so the
    # scale, the bounds and the mandible attach point stay as they were.
    ellipsoid((0.044, 0, 0.0548), (0.016, 0.0070, 0.0080), b)
    ellipsoid((-0.040, 0, 0.054), (0.0075, 0.0055, 0.0075), b)   # petiole
    ellipsoid((-0.050, 0, 0.056), (0.0075, 0.0060, 0.0080), b)   # postpetiole
    ellipsoid((-0.084, 0, 0.056), (0.032, 0.023, 0.022), b, pitch=-0.10)  # gaster
    # dorsal spines: three pairs on the thorax, pointing up, back and out
    for x, z, ln in ((0.024, 0.066, 0.011), (0.004, 0.065, 0.010), (-0.018, 0.064, 0.011)):
        for sy in (1, -1):
            base = (x, sy * 0.0065, z)
            tip = (x - 0.006, sy * 0.011, z + ln)
            tube(base, tip, 0.0032, 0.0, b, b, apex=True)
    # mandibles (open, tips curve inward) --------------------------------
    for sy, side in ((1, 0.0), (-1, 1.0)):
        pts = [(0.080, sy * 0.009, 0.050), (0.092, sy * 0.016, 0.047),
               (0.104, sy * 0.014, 0.046), (0.113, sy * 0.007, 0.047)]
        rad = [0.0065, 0.0052, 0.0034, 0.0014]
        chain(pts, rad, [uvset(0, 0, P_MAND, side)] * 4)
    # antennae: scape, elbow, funiculus, club -----------------------------
    for sy, side in ((1, 0.0), (-1, 1.0)):
        pts = [(0.082, sy * 0.008, 0.064), (0.098, sy * 0.016, 0.083),
               (0.113, sy * 0.026, 0.078), (0.121, sy * 0.034, 0.066)]
        # SM_Ant3: the funiculus and club reach ANTENNA_REACH times as far from the elbow; base and scape stay
        elbow = Vector(pts[1])
        pts = pts[:2] + [tuple(elbow + (Vector(p) - elbow) * ANTENNA_REACH) for p in pts[2:]]
        rad = [0.0022, 0.0018, 0.0015, 0.0027]
        chain(pts, rad, [uvset(0, 0, P_ANT, side)] * 4)
    # legs ---------------------------------------------------------------
    for pair, pts in LEGS.items():
        for sy, side in ((1, 0.0), (-1, 1.0)):
            tripod = 0.25 if (pair + int(side)) % 2 == 0 else 0.75
            P = [(x, sy * y, z) for x, y, z in pts]
            lengths = [(Vector(P[i + 1]) - Vector(P[i])).length for i in range(3)]
            total = sum(lengths)
            vs, acc = [0.0], 0.0
            for ln in lengths:
                acc += ln
                vs.append(acc / total)
            uvs = [uvset(tripod, v, P_LEG, side, PAIR_U[pair]) for v in vs]
            chain(P, LEG_RADII, uvs, ball_scale=1.12)
            # coxa ball at the hip (body-side end of the leg, v = 0)
            ellipsoid(P[0], (0.0075, 0.0075, 0.0075), uvs[0], res=JOINT_RES)


def make_object():
    global bm
    bm = bmesh.new()
    attrs.clear()
    build()
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    for f in bm.faces:
        f.smooth = True

    # transform: scale to length, drop feet to Z=0
    xs = [v.co.x for v in bm.verts]
    # SM_Ant2 was scaled by its full x extent, whose front end is its antenna club (LENGTH_REF_FRONT); keeping that
    # reference keeps the scale (0.83493) for any ANTENNA_REACH.
    s = BODY_LENGTH / (LENGTH_REF_FRONT - min(xs))
    mand_tips = [Vector((0.113, sy * 0.007, 0.047)) for sy in (1, -1)]
    attach = sum(mand_tips, Vector()) / 2
    # bring the socket slightly inside the tips so a carried fragment sits between them
    attach.x -= 0.004
    minz = min(v.co.z for v in bm.verts) * s
    for v in bm.verts:
        v.co = v.co * s
        v.co.z -= minz
    attach = attach * s
    attach.z -= minz

    me = bpy.data.meshes.new(MESH_NAME)
    layers = [bm.loops.layers.uv.new(n) for n in ("UV0", "UV1", "UV2")]
    for f in bm.faces:
        for lp in f.loops:
            for k, layer in enumerate(layers):
                lp[layer].uv = attrs[lp.vert][k]
    bm.to_mesh(me)
    tri = len(me.polygons)
    bm.free()

    mat = bpy.data.materials.new("M_Ant")
    mat.diffuse_color = (0.30, 0.10, 0.04, 1.0)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (0.30, 0.10, 0.04, 1.0)
        bsdf.inputs["Roughness"].default_value = 0.45
    me.materials.append(mat)
    ob = bpy.data.objects.new(MESH_NAME, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob, tri, attach, s, -minz


# ---------------------------------------------------------------- scene / render / export
def clear_scene():
    if bpy.context.object and bpy.context.object.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    for ob in list(bpy.data.objects):
        bpy.data.objects.remove(ob, do_unlink=True)
    for coll in (bpy.data.meshes, bpy.data.materials, bpy.data.cameras, bpy.data.lights):
        for d in list(coll):
            coll.remove(d)


def look_at(ob, target):
    d = Vector(target) - ob.location
    ob.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()


def render_previews(path_a, path_b):
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_EEVEE" if "BLENDER_EEVEE" in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items] else "BLENDER_EEVEE_NEXT"
    sc.render.resolution_x, sc.render.resolution_y = 1000, 700
    sc.render.film_transparent = False
    world = bpy.data.worlds.get("World") or bpy.data.worlds.new("World")
    sc.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.55, 0.62, 0.70, 1)
        bg.inputs["Strength"].default_value = 1.0
    ld = bpy.data.lights.new("PreviewSun", "SUN")
    ld.energy = 4.0
    lo = bpy.data.objects.new("PreviewSun", ld)
    sc.collection.objects.link(lo)
    lo.rotation_euler = (math.radians(50), math.radians(10), math.radians(-35))
    cd = bpy.data.cameras.new("PreviewCam")
    cd.lens = 70
    co = bpy.data.objects.new("PreviewCam", cd)
    sc.collection.objects.link(co)
    sc.camera = co
    tgt = (0.0, 0.0, 0.045)
    for loc, path in (((0.42, -0.42, 0.28), path_a), ((0.0, -0.65, 0.05), path_b)):
        co.location = loc
        look_at(co, tgt)
        sc.render.filepath = path
        bpy.ops.render.render(write_still=True)
    for o in (co, lo):
        bpy.data.objects.remove(o, do_unlink=True)


# ---------------------------------------------------------------- idle check (M_Ant3's AntIdle node)
# The foreleg's groom pose for solve_groom(): unit directions of femur, tibia and tarsus in Unreal mesh space for the
# RIGHT foreleg (+Y), and the stroke (the raised leg slides along the antenna): a rotation about the hip, axis and
# angle at stroke 1. solve_groom() turns this into the GROOM_* / STROKE_* constants of ant_idle.hlsl.
GROOM_POSE = {
    "femur": (0.794, 0.541, 0.277),
    "tibia": (0.938, -0.152, -0.312),
    "tarsus": (-0.303, 0.610, -0.732),
    "stroke_axis": (-0.143, 0.796, 0.588),
    "stroke_deg": 9.0,
}
# Poses rendered by check_idle (radians): name -> (IdleAntL, IdleAntR, IdleHead, IdleLeg), as AAntPawn sets them
# (FAntIdleTuning defaults for the long antennae of SM_Ant3).
IDLE_POSES = {
    "rest": ((0, 0, 0), (0, 0, 0), (0, 0, 0), (0, 0, 0)),
    "sweep": ((0.40, 0.26, 0.0), (-0.30, 0.20, 0.0), (0.0, 0.14, 0.0), (0, 0, 0)),
    "tap": ((0.05, 0.87, 0.0), (0.10, 0.26, 0.0), (0.0, 0.14, 0.0), (0, 0, 0)),
    "turn": ((-0.45, 0.10, 0.0), (0.45, 0.10, 0.0), (0.55, 0.05, 0.0), (0, 0, 0)),
    "groom_a": ((-0.15, 0.85, 0.52), (0.10, 0.20, 0.0), (-0.12, 0.24, 0.0), (1.0, 0.0, -1.0)),
    "groom_b": ((-0.15, 0.85, 0.68), (0.10, 0.20, 0.0), (-0.12, 0.24, 0.0), (1.0, 0.0, 1.0)),
}


def read_idle_constants(path=None):
    """The AntIdle node's constants, read from its HLSL file (the one source of these numbers)."""
    with open(path or IDLE_HLSL, "r") as f:
        txt = f.read()
    txt = txt[txt.index("---- BEGIN NODE 1"):txt.index("---- END NODE 1")]
    c = {}
    for m in re.finditer(r"const float3 (\w+) = float3\(([^)]*)\);", txt):
        c[m.group(1)] = Vector([float(x) for x in m.group(2).split(",")])
    for m in re.finditer(r"const float (\w+) = ([-+0-9.eE]+);", txt):
        c[m.group(1)] = float(m.group(2))
    return c


def to_ue(p, s, zoff):
    """Raw script coordinates (before scaling) -> Unreal mesh space in cm (Y flipped: the ant's left is -Y)."""
    return Vector((p[0] * s * 100.0, -p[1] * s * 100.0, (p[2] * s + zoff) * 100.0))


def idle_mesh_constants(s, zoff):
    """What the node's pivots must be for this mesh (right side, +Y in Unreal = -Y in the script)."""
    base, elbow = to_ue((0.082, -0.008, 0.064), s, zoff), to_ue((0.098, -0.016, 0.083), s, zoff)
    j = [to_ue((x, -y, z), s, zoff) for x, y, z in LEGS[0]]
    ln = [(j[i + 1] - j[i]).length for i in range(3)]
    return {"HEAD_PIVOT": to_ue((0.049, 0.0, 0.0545), s, zoff), "ANT_BASE": base, "ANT_ELBOW": elbow,
            "SCAPE_LEN": (elbow - base).length, "LEG_HIP": j[0], "LEG_KNEE": j[1], "LEG_ANKLE": j[2],
            "LEG_VK": ln[0] / sum(ln), "LEG_VA": (ln[0] + ln[1]) / sum(ln)}


def _pitch(v, a):   # nose-down positive, as AI.Pitch
    c, s = math.cos(a), math.sin(a)
    return Vector((c * v.x + s * v.z, v.y, -s * v.x + c * v.z))


def _yaw(v, a):     # toward +Y positive, as AI.Yaw
    c, s = math.cos(a), math.sin(a)
    return Vector((c * v.x - s * v.y, s * v.x + c * v.y, v.z))


def _axang(v, ax, a):
    c, s = math.cos(a), math.sin(a)
    return v * c + ax.cross(v) * s + ax * ax.dot(v) * (1.0 - c)


def idle_offset(p, uv0, uv1, ant_l, ant_r, head, leg, C):
    """Line by line the AntIdle node: p in Unreal mesh cm, uv0/uv1 as Unreal sees them (V flipped)."""
    if sum(abs(x) for x in tuple(ant_l) + tuple(ant_r) + tuple(head) + tuple(leg)) <= 0.0:
        return Vector((0.0, 0.0, 0.0))
    part = int(round(uv1[0] * 5.0))
    sg = 1.0 if p.y >= 0.0 else -1.0
    q = Vector((p.x, p.y * sg, p.z))
    if part == 2:
        a = ant_r if sg > 0.0 else ant_l
        if (q - C["ANT_BASE"]).length > C["SCAPE_LEN"]:
            q = C["ANT_ELBOW"] + _pitch(q - C["ANT_ELBOW"], a[2])
        q = C["ANT_BASE"] + _yaw(_pitch(q - C["ANT_BASE"], a[1]), a[0])
    elif part == 4 and p.x > C["FRONT_X"]:
        g = leg[1] if sg > 0.0 else leg[0]
        if g > 0.0:
            d = 1.0 - uv0[1]
            ah, ak, aa = C["GROOM_ANG_H"] * g, C["GROOM_ANG_K"] * g, C["GROOM_ANG_A"] * g
            H, K, A = C["LEG_HIP"], C["LEG_KNEE"], C["LEG_ANKLE"]
            k2 = H + _axang(K - H, C["GROOM_AX_H"], ah)
            if d <= C["LEG_VK"] + 0.01:
                q = H + _axang(q - H, C["GROOM_AX_H"], ah)
            elif d <= C["LEG_VA"] + 0.01:
                q = k2 + _axang(_axang(q - K, C["GROOM_AX_H"], ah), C["GROOM_AX_K"], ak)
            else:
                a2 = k2 + _axang(_axang(A - K, C["GROOM_AX_H"], ah), C["GROOM_AX_K"], ak)
                q = a2 + _axang(_axang(_axang(q - A, C["GROOM_AX_H"], ah), C["GROOM_AX_K"], ak), C["GROOM_AX_A"], aa)
            q = H + _axang(q - H, C["STROKE_AX"], C["STROKE_ANG"] * leg[2] * g)
    out = Vector((q.x, q.y * sg, q.z))
    if 1 <= part <= 3:
        w = 1.0
    elif part == 0:
        t = min(max((p.x - C["NECK_X0"]) / (C["NECK_X1"] - C["NECK_X0"]), 0.0), 1.0)
        w = t * t * (3.0 - 2.0 * t)
    else:
        w = 0.0
    if w > 0.0:
        out = C["HEAD_PIVOT"] + _yaw(_pitch(out - C["HEAD_PIVOT"], head[1] * w), head[0] * w)
    return out - p


def _minrot(a, b):
    a, b = a.normalized(), b.normalized()
    ax = a.cross(b)
    if ax.length < 1e-9:
        return Vector((0.0, 0.0, 1.0)), 0.0
    return ax.normalized(), math.atan2(ax.length, a.dot(b))


def solve_groom(C, pose=None):
    """GROOM_* and STROKE_* constants for ant_idle.hlsl from GROOM_POSE (segment directions; lengths from the mesh)."""
    pose = pose or GROOM_POSE
    H, K, A = C["LEG_HIP"], C["LEG_KNEE"], C["LEG_ANKLE"]
    j = LEGS[0]
    tarsus_rest = Vector((j[3][0] - j[2][0], j[2][1] - j[3][1], j[3][2] - j[2][2]))   # right side: script Y negated
    kg = H + Vector(pose["femur"]).normalized() * (K - H).length
    ag = kg + Vector(pose["tibia"]).normalized() * (A - K).length
    axh, angh = _minrot(K - H, kg - H)
    axk, angk = _minrot(_axang(A - K, axh, angh), ag - kg)
    t_now = _axang(_axang(tarsus_rest, axh, angh), axk, angk)
    axa, anga = _minrot(t_now, Vector(pose["tarsus"]))
    return {"GROOM_AX_H": axh, "GROOM_ANG_H": angh, "GROOM_AX_K": axk, "GROOM_ANG_K": angk,
            "GROOM_AX_A": axa, "GROOM_ANG_A": anga, "STROKE_AX": Vector(pose["stroke_axis"]).normalized(),
            "STROKE_ANG": math.radians(pose["stroke_deg"])}


def hlsl_lines(consts):
    out = []
    for k, v in consts.items():
        if isinstance(v, Vector):
            out.append("const float3 %s = float3(%.4f, %.4f, %.4f);" % (k, v.x, v.y, v.z))
        else:
            out.append("const float %s = %.5f;" % (k, v))
    return out


def render_views(views, ground=True):
    """views: (camera location, target, path) in metres; a sun, a sky and (ground) a bark-brown plane at Z = 0."""
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_EEVEE" if "BLENDER_EEVEE" in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items] else "BLENDER_EEVEE_NEXT"
    sc.render.resolution_x, sc.render.resolution_y = 800, 560
    world = bpy.data.worlds.get("World") or bpy.data.worlds.new("World")
    sc.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.55, 0.62, 0.70, 1)
        bg.inputs["Strength"].default_value = 1.0
    temp = []
    ld = bpy.data.lights.new("CheckSun", "SUN")
    ld.energy = 4.0
    lo = bpy.data.objects.new("CheckSun", ld)
    sc.collection.objects.link(lo)
    lo.rotation_euler = (math.radians(50), math.radians(10), math.radians(-35))
    temp.append(lo)
    if ground:
        gm = bpy.data.meshes.new("CheckGround")
        h = 0.4
        gm.from_pydata([(-h, -h, 0), (h, -h, 0), (h, h, 0), (-h, h, 0)], [], [(0, 1, 2, 3)])
        mat = bpy.data.materials.new("CheckBark")
        mat.diffuse_color = (0.22, 0.17, 0.12, 1.0)
        mat.use_nodes = True
        b = mat.node_tree.nodes.get("Principled BSDF")
        if b:
            b.inputs["Base Color"].default_value = (0.22, 0.17, 0.12, 1.0)
        gm.materials.append(mat)
        go = bpy.data.objects.new("CheckGround", gm)
        sc.collection.objects.link(go)
        temp.append(go)
    cd = bpy.data.cameras.new("CheckCam")
    cd.lens = 70
    co = bpy.data.objects.new("CheckCam", cd)
    sc.collection.objects.link(co)
    sc.camera = co
    temp.append(co)
    for loc, tgt, path in views:
        co.location = loc
        look_at(co, tgt)
        sc.render.filepath = path
        bpy.ops.render.render(write_still=True)
    for o in temp:
        bpy.data.objects.remove(o, do_unlink=True)


def check_idle(ob, folder, s, zoff):
    """Applies idle_offset to the mesh for each of IDLE_POSES and renders it; checks the node's constants."""
    os.makedirs(folder, exist_ok=True)
    C = read_idle_constants()
    report = {}
    want = idle_mesh_constants(s, zoff)
    worst = 0.0
    for k, v in want.items():
        have = C[k]
        d = (have - v).length if isinstance(v, Vector) else abs(have - v)
        worst = max(worst, d)
        if d > 2e-3:
            print("make_ant: ant_idle.hlsl %s is %s, the mesh needs %s" % (k, have, v))
    report["pivot_mismatch_cm"] = round(worst, 5)
    # Pose design aids (headless runs): ANT_GROOM_POSE (JSON like GROOM_POSE), ANT_IDLE_USE_SOLVED=1 (render with the
    # solved groom constants instead of the file's), ANT_IDLE_POSES (JSON like IDLE_POSES), ANT_CHECK_VIEWS ("3q,top").
    import json
    solved = solve_groom(C, json.loads(os.environ["ANT_GROOM_POSE"]) if os.environ.get("ANT_GROOM_POSE") else None)
    if os.environ.get("ANT_IDLE_USE_SOLVED") == "1":
        C.update(solved)
    poses = json.loads(os.environ["ANT_IDLE_POSES"]) if os.environ.get("ANT_IDLE_POSES") else IDLE_POSES
    report["groom_mismatch"] = round(max(((C[k] - v).length if isinstance(v, Vector) else abs(C[k] - v)) for k, v in solved.items()), 5)
    print("make_ant: groom constants from GROOM_POSE:\n" + "\n".join(hlsl_lines(solved)))
    me = ob.data
    lay0, lay1 = me.uv_layers["UV0"].data, me.uv_layers["UV1"].data
    uv0, uv1 = {}, {}
    for lp in me.loops:
        a, b = lay0[lp.index].uv, lay1[lp.index].uv
        uv0[lp.vertex_index] = (a[0], 1.0 - a[1])     # as Unreal sees them (V flipped on import)
        uv1[lp.vertex_index] = (b[0], 1.0 - b[1])
    rest = [v.co.copy() for v in me.vertices]
    rest_ue = [Vector((c.x * 100.0, -c.y * 100.0, c.z * 100.0)) for c in rest]
    # the front-leg test: front leg vertices all above FRONT_X, middle and rear legs all below it
    legs = [i for i in range(len(rest)) if int(round(uv1[i][0] * 5.0)) == 4]
    lay2 = me.uv_layers["UV2"].data
    pair = {}
    for lp in me.loops:
        pair[lp.vertex_index] = lay2[lp.index].uv[0]
    fx = [rest_ue[i].x for i in legs if pair[i] < 0.25]
    ox = [rest_ue[i].x for i in legs if pair[i] >= 0.25]
    report["front_leg_min_x"], report["other_legs_max_x"] = round(min(fx), 4), round(max(ox), 4)
    if not (max(ox) < C["FRONT_X"] < min(fx)):
        print("make_ant: FRONT_X %.3f does not separate the front legs (from %.3f) from the others (to %.3f)" % (C["FRONT_X"], min(fx), max(ox)))
    views = {
        "3q": ((0.30, -0.30, 0.20), (0.03, 0.0, 0.04)),
        "side": ((0.03, -0.48, 0.04), (0.03, 0.0, 0.04)),
        "front": ((0.48, 0.0, 0.09), (0.03, 0.0, 0.04)),
        "top": ((0.03, 0.0, 0.52), (0.03, 0.0, 0.0)),
        "game": ((-0.42, 0.0, 0.30), (0.04, 0.0, 0.03)),
    }
    only = os.environ.get("ANT_CHECK_VIEWS")
    if only:
        views = {k: v for k, v in views.items() if k in only.split(",")}
    for name, (al, ar, hd, lg) in poses.items():
        lowest = {}
        biggest = 0.0
        for i, v in enumerate(me.vertices):
            off = idle_offset(rest_ue[i], uv0[i], uv1[i], al, ar, hd, lg, C)
            biggest = max(biggest, off.length)
            pu = rest_ue[i] + off
            v.co = Vector((pu.x / 100.0, -pu.y / 100.0, pu.z / 100.0))
            if int(round(uv1[i][0] * 5.0)) == 2:
                side = "R" if rest_ue[i].y > 0 else "L"
                lowest[side] = min(lowest.get(side, 1e9), pu.z)
        me.update()
        report[name] = {"max_offset_cm": round(biggest, 4), "antenna_lowest_cm": {k: round(z, 3) for k, z in lowest.items()}}
        render_views([(loc, tgt, os.path.join(folder, "idle_%s_%s.png" % (name, vn))) for vn, (loc, tgt) in views.items()])
    for i, v in enumerate(me.vertices):
        v.co = rest[i]
    me.update()
    return report


def export_fbx(ob, path):
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"},
                             add_leaf_bones=False, bake_anim=False, path_mode="STRIP")


def main():
    clear_scene()
    ob, tri, attach, s, zoff = make_object()
    bb = [tuple(round(c, 5) for c in (min(v.co[i] for v in ob.data.vertices),
                                      max(v.co[i] for v in ob.data.vertices))) for i in range(3)]
    info = {"mesh": MESH_NAME, "antenna_reach": ANTENNA_REACH, "triangles": tri, "bbox_min_max_xyz": bb,
            "mandible_attach": tuple(round(c, 5) for c in attach), "scale": round(s, 6), "z_shift": round(zoff, 7)}
    if CHECK_DIR:
        info["idle"] = check_idle(ob, CHECK_DIR, s, zoff)
    if EXPORT:
        os.makedirs(OUT_DIR, exist_ok=True)
        prefix = os.path.join(OUT_DIR, FILE_STEM.lower() + "_preview")
        if RENDER_PREVIEWS:
            render_previews(prefix + "_3q.png", prefix + "_side.png")
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT_DIR, FILE_STEM + ".blend"))
        export_fbx(ob, os.path.join(OUT_DIR, MESH_NAME + ".fbx"))
    print("make_ant:", info)
    return info


result = main()
