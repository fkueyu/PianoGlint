#!/usr/bin/env python3
"""
PianoGlint 12V LED controller enclosure.

Parametric Blender build script.  Units are millimetres (1 Blender unit = 1 mm).
Run headless:
    /Applications/Blender.app/Contents/MacOS/Blender --background --factory-startup \
        --python build_enclosure.py

The script builds four printable parts plus a fit-check coupon, exports binary
STLs into ./stl, saves ./piano_glint_enclosure.blend and prints a dimension
report.  Geometry is intentionally built as simple prisms + exact booleans so
every wall thickness stays measurable and editable.
"""
import bpy
import bmesh
import math
import os
import sys
from mathutils import Vector, Matrix

# ----------------------------------------------------------------------------
# PARAMETERS  (edit these, then re-run)
# ----------------------------------------------------------------------------
L, W, H = 76.0, 40.0, 32.0          # base outer size, base height (lid adds 3)
WALL, FLOOR, R = 2.0, 2.0, 4.0      # wall, floor, outside corner radius
LID_T = 3.0
S3_LEN, S3_W, S3_T = 61.5, 28.3, 1.6     # ESP32-S3 PCB (without USB noses)
S3_HDR_W = 30.4                           # across the soldered pin headers
S3_X0 = 73.4 - S3_LEN                     # front PCB edge at 73.4, 0.6 behind wall
S3_Z = 3.0                                # PCB underside
PWR_L, PWR_W = 59.5, 25.8
PWR_X0 = 2.0                              # rear edge against inner wall
PWR_Z = S3_Z + S3_T + 8.3                 # 8.3 mm header stack -> 12.9
JACK_Y, JACK_Z = 23.5, 20.0
JACK_R = 4.6                              # 9.2 mm through hole
MR_Y, MR_Z = 20.0, 22.0                   # MR30 socket centre
MR_W, MR_H = 11.9, 4.9                    # connector body cross-section
MR_L = 15.4                               # body + rear boot length
MR_OPEN_W, MR_OPEN_H = 12.4, 5.4
USB_Y = (20.0 - 6.35, 20.0 + 6.35)        # two USB-C centres
USB_Z = 6.35
USB_OPEN_W, USB_OPEN_H = 9.6, 4.0
LID_SCREWS = [(29.5, 5.5), (29.5, 34.5), (59.5, 5.5), (59.5, 34.5)]
LUG = (26.0, 33.0, 1.0, 9.0)              # x0,x1, y0(in wall),y1, z 20..32
LUG_Z0 = 20.0
LOGO = "PianoGlint"
FONT_PATH = "/System/Library/Fonts/Avenir Next.ttc"
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "stl")
BLEND = os.path.join(os.path.dirname(os.path.abspath(__file__)), "piano_glint_enclosure.blend")

# ----------------------------------------------------------------------------
# small helpers
# ----------------------------------------------------------------------------
def deselect():
    for o in bpy.context.selected_objects:
        o.select_set(False)

def activate(o):
    deselect()
    o.select_set(True)
    bpy.context.view_layer.objects.active = o

def link(o):
    bpy.context.collection.objects.link(o)
    return o

def new_mesh_obj(name, bm):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    link(ob)
    for p in me.polygons:
        p.use_smooth = False
    return ob

def boolean(target, cutter, op="DIFFERENCE"):
    activate(target)
    m = target.modifiers.new("bool", "BOOLEAN")
    m.operation = op
    m.solver = "EXACT"
    m.object = cutter
    m.use_self = False
    bpy.ops.object.modifier_apply(modifier=m.name)
    bpy.data.objects.remove(cutter, do_unlink=True)

def bevel(ob, width=0.4, segments=2, angle=30.0):
    if width <= 0:
        return
    activate(ob)
    m = ob.modifiers.new("bevel", "BEVEL")
    m.width = width
    m.segments = segments
    m.limit_method = "ANGLE"
    m.angle_limit = math.radians(angle)
    m.harden_normals = False
    bpy.ops.object.modifier_apply(modifier=m.name)

def rounded_rect(w, h, r, seg=8):
    """CCW rounded rectangle centred at origin in the (u,v) plane."""
    r = min(r, w / 2, h / 2)
    pts = []
    corners = [(w/2-r, h/2-r, 0), (-w/2+r, h/2-r, 90),
               (-w/2+r, -h/2+r, 180), (w/2-r, -h/2+r, 270)]
    for cx, cy, a0 in corners:
        for i in range(seg + 1):
            a = math.radians(a0 + 90.0 * i / seg)
            pts.append((cx + r*math.cos(a), cy + r*math.sin(a)))
    # drop duplicate corner joints
    out = []
    for p in pts:
        if not out or (abs(p[0]-out[-1][0]) + abs(p[1]-out[-1][1])) > 1e-6:
            out.append(p)
    if abs(out[0][0]-out[-1][0]) + abs(out[0][1]-out[-1][1]) < 1e-6:
        out.pop()
    return out

def prism_profile(pts, axis, a0, a1, name):
    """Extrude a 2D profile along an axis. axis: 'x','y','z'.
    pts are (u,v); for z: (x,y); for x: (y,z); for y: (x,z)."""
    bm = bmesh.new()
    lo, hi = [], []
    for u, v in pts:
        if axis == 'z':
            lo.append(bm.verts.new((u, v, a0))); hi.append(bm.verts.new((u, v, a1)))
        elif axis == 'x':
            lo.append(bm.verts.new((a0, u, v))); hi.append(bm.verts.new((a1, u, v)))
        else:
            lo.append(bm.verts.new((u, a0, v))); hi.append(bm.verts.new((u, a1, v)))
    bm.faces.new(list(reversed(lo)))
    bm.faces.new(hi)
    n = len(pts)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    return new_mesh_obj(name, bm)

def rbox(name, x0, x1, y0, y1, z0, z1):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(x1-x0, y1-y0, z1-z0), verts=list(bm.verts))
    bmesh.ops.translate(bm, vec=((x0+x1)/2, (y0+y1)/2, (z0+z1)/2), verts=list(bm.verts))
    return new_mesh_obj(name, bm)

def rrect_xy(name, x0, x1, y0, y1, z0, z1, r):
    pts = [(x0 + (x1-x0)/2 + u, y0 + (y1-y0)/2 + v) for u, v in rounded_rect(x1-x0, y1-y0, r)]
    return prism_profile(pts, 'z', z0, z1, name)

def rrect_yz(name, x0, x1, y0, y1, z0, z1, r):
    cy, cz = (y0+y1)/2, (z0+z1)/2
    pts = [(cy + u, cz + v) for u, v in rounded_rect(y1-y0, z1-z0, r)]
    return prism_profile(pts, 'x', x0, x1, name)

def cyl_x(name, radius, x0, x1, y, z, seg=64):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=seg,
                          radius1=radius, radius2=radius, depth=x1-x0)
    bmesh.ops.rotate(bm, cent=(0,0,0), matrix=__import__('mathutils').Matrix.Rotation(math.pi/2, 3, 'Y'), verts=list(bm.verts))
    bmesh.ops.translate(bm, vec=((x0+x1)/2, y, z), verts=list(bm.verts))
    return new_mesh_obj(name, bm)

def cyl_z(name, radius, x, y, z0, z1, seg=64):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=seg,
                          radius1=radius, radius2=radius, depth=z1-z0)
    bmesh.ops.translate(bm, vec=(x, y, (z0+z1)/2), verts=list(bm.verts))
    return new_mesh_obj(name, bm)

def cone_z(name, r1, r2, x, y, z0, z1, seg=64):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=seg,
                          radius1=r1, radius2=r2, depth=z1-z0)
    bmesh.ops.translate(bm, vec=(x, y, (z0+z1)/2), verts=list(bm.verts))
    return new_mesh_obj(name, bm)

def add_text(name, body, size, x, y, z, rot=(0,0,0), extrude=0.4, font_path=FONT_PATH, spacing=1.0):
    cu = bpy.data.curves.new(name + "Curve", type='FONT')
    cu.body = body
    cu.size = size
    cu.align_x = 'CENTER'
    cu.align_y = 'CENTER'
    cu.extrude = extrude
    cu.space_character = spacing
    try:
        cu.font = bpy.data.fonts.load(font_path)
    except Exception:
        cu.font = bpy.data.fonts.load("/System/Library/Fonts/Supplemental/Arial Bold.ttf")
    ob = bpy.data.objects.new(name, cu)
    link(ob)
    ob.location = (x, y, z)
    ob.rotation_euler = rot
    activate(ob)
    bpy.ops.object.convert(target='MESH')
    return ob

def join(objs, name):
    activate(objs[0])
    for o in objs:
        o.select_set(True)
    bpy.ops.object.join()
    ob = bpy.context.object
    ob.name = name
    return ob

def volume(ob):
    bm = bmesh.new(); bm.from_mesh(ob.data)
    v = abs(bm.calc_volume(signed=True))
    bm.free()
    return v

def nonmanifold(ob):
    bm = bmesh.new(); bm.from_mesh(ob.data)
    n = sum(1 for e in bm.edges if not e.is_manifold)
    bm.free()
    return n

def bbox(ob):
    cs = [ob.matrix_world @ Vector(c) for c in ob.bound_box]
    mn = Vector((min(c.x for c in cs), min(c.y for c in cs), min(c.z for c in cs)))
    mx = Vector((max(c.x for c in cs), max(c.y for c in cs), max(c.z for c in cs)))
    return mn, mx

def export_stl(ob, filename, flip=False):
    os.makedirs(OUT, exist_ok=True)
    cp = ob.copy(); cp.data = ob.data.copy()
    link(cp)
    if flip:
        cp.rotation_euler[0] = math.pi
        activate(cp)
        bpy.ops.object.transform_apply(rotation=True)
    # place on bed, centred in XY
    mn, mx = bbox(cp)
    cp.location.x += -(mn.x + mx.x)/2
    cp.location.y += -(mn.y + mx.y)/2
    cp.location.z += -mn.z
    activate(cp)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    path = os.path.join(OUT, filename)
    bpy.ops.wm.stl_export(filepath=path, export_selected_objects=True,
                          ascii_format=False, apply_modifiers=True)
    print(f"  STL {filename:32s} bbox {mx.x-mn.x:6.2f} x {mx.y-mn.y:6.2f} x {mx.z-mn.z:6.2f}  vol {volume(cp)/1000:8.2f} cm3  nonmanifold {nonmanifold(cp)}")
    bpy.data.objects.remove(cp, do_unlink=True)

# ----------------------------------------------------------------------------
# BUILD
# ----------------------------------------------------------------------------
def build_base():
    outer = rrect_xy("BaseOuter", 0, L, 0, W, 0, H, R)
    inner = rrect_xy("BaseInner", WALL, L-WALL, WALL, W-WALL, FLOOR, H+1, 2.0)
    boolean(outer, inner)
    base = outer
    base.name = "Base"

    # --- S3 tray: rear ledge + back stop, side locating ledges, front corner pads
    feats = []
    feats.append(rbox("S3RearLedge", 11.7, 13.9, 4.5, 35.5, 1.5, S3_Z))
    feats.append(rbox("S3RearStop", 11.1, 11.8, 4.5, 35.5, 2.0, 6.6))
    feats.append(rbox("S3SideL", 13.5, L-WALL, 2.0, 4.65, 2.0, 4.2))
    feats.append(rbox("S3SideR", 13.5, L-WALL, 35.35, W-WALL, 2.0, 4.2))
    feats.append(rbox("S3FrontL", 71.4, L-WALL, 4.8, 8.0, 2.0, S3_Z))
    feats.append(rbox("S3FrontR", 71.4, L-WALL, 32.0, 35.2, 2.0, S3_Z))
    # centre the S3 sideways using the gap between its two USB-C sockets
    feats.append(rbox("USBGuide", L-WALL-0.55, L-WALL, 18.55, 21.45, 2.0, 9.0))
    for f in feats:
        boolean(base, f, "UNION")

    # --- cutouts
    # MR30 rear opening (with a shallow outside bezel recess)
    c = rrect_yz("CutMR", -1, 3, MR_Y-MR_OPEN_W/2, MR_Y+MR_OPEN_W/2,
                 MR_Z-MR_OPEN_H/2, MR_Z+MR_OPEN_H/2, 1.8)
    boolean(base, c)
    c = rrect_yz("CutMRBezel", -0.8, 0.8, MR_Y-6.9, MR_Y+6.9, MR_Z-3.4, MR_Z+3.4, 2.4)
    boolean(base, c)

    # DC jack on the FRONT face, above the right USB-C (power board flipped 180 deg)
    c = cyl_x("CutJack", JACK_R, L-WALL-1, L+1, JACK_Y, JACK_Z); boolean(base, c)
    c = cyl_x("CutJackRecess", 5.8, L-1.2, L+0.4, JACK_Y, JACK_Z); boolean(base, c)

    # USB-C: two slots + shallow outside recesses
    for yc in USB_Y:
        c = rrect_yz("CutUSB", L-WALL-1, L+1, yc-USB_OPEN_W/2, yc+USB_OPEN_W/2,
                     USB_Z-USB_OPEN_H/2, USB_Z+USB_OPEN_H/2, 1.8)
        boolean(base, c)
        c = rrect_yz("CutUSBRecess", L-1.1, L+0.2, yc-5.4, yc+5.4, USB_Z-2.6, USB_Z+2.6, 2.6)
        boolean(base, c)

    # side vents (3 per side)
    for zc in (26.5, 29.0):
        for y0, y1 in [(-1, 3), (W-WALL-1, W+1)]:
            c = rrect_yz("CutVent", 36.0, 46.0, y0, y1, zc-1.1, zc+1.1, 1.1)
            boolean(base, c)

    # rubber feet recesses
    for x, y in [(10,10),(66,10),(10,30),(66,30)]:
        c = cyl_z("CutFoot", 3.1, x, y, -1.0, 1.0); boolean(base, c)


    # front "+" polarity mark next to the DC jack
    mark = add_text("Plus", "+", 4.0, L-0.6, JACK_Y, 27.6, rot=(0, math.pi/2, 0), extrude=0.6)
    boolean(base, mark)
    # debossed wordmark on the front face, above the left USB-C port
    logo = add_text("Logo", LOGO, 3.4, 0, 0, 0, rot=(0,0,0), extrude=0.6, spacing=1.04)
    logo.matrix_world = Matrix(((0,0,1,L-0.6),
                                (1,0,0,10.0),
                                (0,1,0,19.0),
                                (0,0,0,1)))
    bpy.context.view_layer.update()
    boolean(base, logo)
    # tiny pin-1 dot above the MR30 opening
    c = cyl_x("CutPinDot", 0.8, -0.4, 0.45, MR_Y-4.7, MR_Z+4.0); boolean(base, c)

    bevel(base, 0.4, 2, 30)
    # lid snap groove around the inner wall + rear finger notch (after bevel)
    go = rrect_xy("GrooveOuter", 1.5, L-1.5, 1.5, W-1.5, 30.4, 31.1, 2.25)
    gi = rrect_xy("GrooveInner", 2.02, L-2.02, 2.02, W-2.02, 30.3, 31.2, 2.02)
    boolean(go, gi)
    boolean(base, go)
    c = rrect_yz("CutFinger", -1.0, 3.0, 5.0, 17.0, 28.8, H+1.0, 1.5); boolean(base, c)
    base.name = "PianoGlint_Base"
    return base

def build_lid():
    """Tool-free snap cap: inner snap bead + rear-left finger notch."""
    plate = rrect_xy("Lid", 0, L, 0, W, H, H+LID_T, R)
    # inner lip ring (0.1-0.2 mm clearance inside the base)
    lip_o = rrect_xy("LipOuter", 2.1, L-2.1, 2.1, W-2.1, H-2.5, H+0.1, 1.8)
    lip_i = rrect_xy("LipInner", 3.3, L-3.3, 3.3, W-3.3, H-2.6, H+0.2, 1.2)
    boolean(lip_o, lip_i)
    boolean(plate, lip_o, "UNION")
    # snap bead on the outside of the lip -> base groove
    ro = rrect_xy("BeadOuter", 1.7, L-1.7, 1.7, W-1.7, H-1.6, H-0.9, 2.1)
    ri = rrect_xy("BeadInner", 2.1, L-2.1, 2.1, W-2.1, H-1.7, H-0.8, 1.8)
    boolean(ro, ri)
    boolean(plate, ro, "UNION")
    # finger notch at rear-left
    c = rrect_xy("CutFinger", -1.0, 4.2, 5.0, 17.0, H-2.6, H+1.0, 2.0); boolean(plate, c)
    bevel(plate, 0.5, 2, 30)
    plate.name = "PianoGlint_Lid"
    return plate

def build_clamp():
    # U cradle around the MR30 body, bolted to the inside of the rear wall.
    y0, y1 = MR_Y - 9.8, MR_Y + 10.25       # 10.2 .. 30.25
    x0, x1 = WALL, WALL + 6.0                # 2 .. 8
    z0, z1 = 17.2, 25.6
    base = rbox("ClampBase", x0, x1, y0, y1, z0, z1)
    c = rbox("CutChannel", x0-1, x1+1, MR_Y-6.25, MR_Y+6.25, 19.4, z1+1)
    boolean(base, c)
    # small chamfer/lead-in at the back of the channel
    for y, x in []:
        pass
    # M2.5 pilots
    for y in (MR_Y-8.0, MR_Y+8.5):
        c = cyl_z("CutPilot", 1.05, x0+3.0, y, 19.4, z1+1); boolean(base, c)
    bevel(base, 0.35, 2, 30)
    base.name = "MR30_Clamp_Base"

    cap = rbox("ClampCap", x0, x1, y0, y1, z1, z1+2.5)
    # pressure pad reaches down onto the connector's top
    pad = rbox("Pad", x0, x1, MR_Y-6.15, MR_Y+6.15, 24.15, z1)
    boolean(cap, pad, "UNION")
    for y in (MR_Y-8.0, MR_Y+8.5):
        c = cyl_z("CutScrew", 1.4, x0+3.0, y, z1-1, z1+3.5); boolean(cap, c)
        c = cyl_z("CutCBore", 2.4, x0+3.0, y, z1+1.0, z1+3.5); boolean(cap, c)
    bevel(cap, 0.3, 2, 30)
    cap.name = "MR30_Clamp_Cap"
    return base, cap

def build_fitcheck():
    plate = rrect_xy("FitPlate", 0, 52, 0, 30, 0, 3, 3.0)
    c = rrect_xy("CutMR", 9-MR_OPEN_W/2, 9+MR_OPEN_W/2, 19-MR_OPEN_H/2, 19+MR_OPEN_H/2, -1, 4, 1.8)
    boolean(plate, c)
    c = rrect_xy("CutUSB", 26-USB_OPEN_W/2, 26+USB_OPEN_W/2, 19-USB_OPEN_H/2, 19+USB_OPEN_H/2, -1, 4, 1.8)
    boolean(plate, c)
    c = cyl_z("CutJack", JACK_R, 43, 19, -1, 4); boolean(plate, c)
    for label, x in [("MR30", 9), ("USB-C", 26), ("DC 5.5", 43)]:
        t = add_text("L"+label, label, 2.4, x, 7.5, 2.4, extrude=0.7)
        boolean(plate, t)
    bevel(plate, 0.3, 2, 30)
    plate.name = "FitCheck_2mm_Wall"
    return plate

def build_all():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.unit_settings.system = 'METRIC'
    sc.unit_settings.scale_length = 0.001
    base = build_base()
    lid = build_lid()
    cb, cc = build_clamp()
    fit = build_fitcheck()
    parts = [base, lid, cb, cc, fit]
    print("\n=== PARTS ===")
    for p in parts:
        mn, mx = bbox(p)
        print(f"{p.name:26s} {mx.x-mn.x:6.2f} x {mx.y-mn.y:6.2f} x {mx.z-mn.z:6.2f}  "
              f"vol {volume(p)/1000:7.2f} cm3  nonmanifold {nonmanifold(p)}")
    return base, lid, cb, cc, fit

if __name__ == "__main__":
    base, lid, cb, cc, fit = build_all()
    export_stl(base, "PianoGlint_Base.stl")
    export_stl(lid, "PianoGlint_Lid.stl", flip=True)
    export_stl(cb, "MR30_Clamp_Base.stl")
    export_stl(cc, "MR30_Clamp_Cap.stl", flip=True)
    export_stl(fit, "FitCheck_2mm_Wall.stl")
    fit.location.x += 120.0
    bpy.ops.wm.save_as_mainfile(filepath=BLEND)
    print("saved", BLEND)
