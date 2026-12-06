"""Preview-only models of the two PCBs, connectors and cables.
Not exported to STL; used by render_scene.py for fit renders."""
import bpy, bmesh, math
from mathutils import Vector
import build_enclosure as B

# ----------------------------------------------------------------------------
# materials
# ----------------------------------------------------------------------------
def material(name, color, metallic=0.0, roughness=0.5, emission=None):
    m = bpy.data.materials.get(name)
    if m:
        return m
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*color, 1)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    if emission:
        bsdf.inputs["Emission Color"].default_value = (*emission[0], 1)
        bsdf.inputs["Emission Strength"].default_value = emission[1]
    return m

M = {}
def mats():
    global M
    M = {
        "pcb": material("PCB_Black", (0.012, 0.016, 0.018), 0, 0.55),
        "pcb2": material("PCB_Power", (0.018, 0.022, 0.024), 0, 0.5),
        "plastic": material("Plastic_Black", (0.025, 0.026, 0.028), 0, 0.42),
        "plastic2": material("Plastic_Dark", (0.05, 0.05, 0.055), 0, 0.5),
        "metal": material("Metal_Silver", (0.62, 0.64, 0.66), 1.0, 0.28),
        "gold": material("Gold_Pad", (0.9, 0.65, 0.25), 1.0, 0.3),
        "yellow": material("MR30_Yellow", (0.85, 0.48, 0.035), 0, 0.32),
        "black": material("Rubber_Black", (0.012, 0.012, 0.013), 0, 0.62),
        "red": material("Wire_Red", (0.5, 0.02, 0.02), 0, 0.45),
        "white": material("Wire_White", (0.75, 0.73, 0.68), 0, 0.45),
        "brass": material("Brass_Screw", (0.62, 0.43, 0.16), 1.0, 0.3),
        "chip": material("Chip_Black", (0.02, 0.02, 0.022), 0, 0.38),
        "led": material("LED_White", (0.9, 0.9, 0.85), 0, 0.25, emission=((1.0, 0.92, 0.75), 0.6)),
        "green": material("Terminal_Green", (0.02, 0.16, 0.07), 0, 0.5),
        "usb_dark": material("USB_Dark", (0.005, 0.005, 0.006), 0, 0.7),
    }

def setmat(o, key):
    o.data.materials.clear()
    o.data.materials.append(M[key])
    return o

def bevel(o, w=0.2, seg=2):
    if w <= 0: return o
    B.activate(o)
    m = o.modifiers.new("bv", "BEVEL"); m.width=w; m.segments=seg
    m.limit_method='ANGLE'; m.angle_limit=math.radians(30)
    bpy.ops.object.modifier_apply(modifier=m.name)
    return o

def box(name, x0,x1, y0,y1, z0,z1, key, bv=0.2):
    o = B.rbox(name, x0,x1,y0,y1,z0,z1)
    if bv: bevel(o, bv, 12 if bv >= 1.5 else (4 if bv >= 1.0 else 2))
    return setmat(o, key)

def rrect(name, x0,x1,y0,y1,z0,z1, r, key, bv=0.0):
    o = B.rrect_xy(name, x0,x1,y0,y1,z0,z1,r)
    if bv: bevel(o, bv, 2)
    return setmat(o, key)

def yzslot(name, x0,x1, y0,y1,z0,z1, r, key):
    o = B.rrect_yz(name, x0,x1,y0,y1,z0,z1,r)
    return setmat(o, key)

def cylx(name, rad, x0,x1,y,z, key, seg=32):
    o = B.cyl_x(name, rad, x0,x1,y,z, seg=seg)
    return setmat(o, key)

def cylz(name, rad, x,y,z0,z1, key, seg=32):
    o = B.cyl_z(name, rad, x,y,z0,z1, seg=seg)
    return setmat(o, key)

def curve(name, pts, radius, key, resolution=16):
    cu = bpy.data.curves.new(name, 'CURVE')
    cu.dimensions = '3D'
    sp = cu.splines.new('BEZIER')
    sp.bezier_points.add(len(pts)-1)
    for bp, p in zip(sp.bezier_points, pts):
        bp.co = Vector(p)
        bp.handle_left_type = bp.handle_right_type = 'AUTO'
    cu.bevel_depth = radius
    cu.bevel_resolution = 4
    cu.resolution_u = resolution
    ob = bpy.data.objects.new(name, cu)
    bpy.context.collection.objects.link(ob)
    setmat(ob, key)
    B.activate(ob)
    bpy.ops.object.convert(target='MESH')
    return ob

# ----------------------------------------------------------------------------
# ESP32-S3 board  (PCB 61.5 x 28.3, USB-C noses to 63.7 overall)
# ----------------------------------------------------------------------------
def make_s3():
    parts = []
    pcb = box("INT_S3_PCB", 11.9, 73.4, 5.85, 34.15, 3.0, 4.6, "pcb", 0.35)
    parts.append(pcb)
    # pin headers + pins
    for y0,y1 in [(5.87,8.37),(31.63,34.13)]:
        parts.append(box("INT_S3_HDR", 12.2, 73.2, y0, y1, 4.6, 7.05, "plastic", 0.15))
        for i in range(21):
            x = 12.6 + i*2.54
            if x > 72.8: break
            parts.append(box("INT_S3_PIN", x-0.32, x+0.32, (y0+y1)/2-0.32, (y0+y1)/2+0.32, 4.6, 13.05, "gold", 0.06))
    # USB-C sockets, faces at 75.6
    for yc in (13.65, 26.35):
        shell = box("INT_USB_Shell", 68.2, 75.6, yc-4.47, yc+4.47, 4.72, 7.98, "metal", 0.5)
        parts.append(shell)
        face = yzslot("INT_USB_Face", 75.55, 75.63, yc-4.15, yc+4.15, 4.95, 7.75, 1.2, "usb_dark")
        parts.append(face)
        # inner tongue
        parts.append(box("INT_USB_Tongue", 73.0, 75.4, yc-3.2, yc+3.2, 6.0, 6.6, "plastic2", 0.1))
    # antenna module
    parts.append(box("INT_S3_Antenna", 14.2, 32.2, 7.3, 32.7, 4.6, 8.15, "metal", 0.4))
    parts.append(box("INT_S3_Ant", 14.2, 18.0, 7.3, 32.7, 8.15, 8.55, "plastic", 0.15))
    # a few components
    parts.append(box("INT_S3_Shield", 34.5, 49.5, 8.0, 18.0, 4.6, 5.35, "metal", 0.25))
    parts.append(box("INT_S3_Chip", 52.0, 60.0, 10.0, 16.0, 4.6, 5.3, "chip", 0.15))
    for yc in (10.5, 20.0):
        parts.append(cylx("INT_Btn", 2.05, 43.0, 44.6, yc, 7.3, "plastic2", 32))
        parts.append(cylx("INT_BtnTop", 1.35, 43.0, 44.8, yc, 7.55, "metal", 32))
    parts.append(box("INT_RGB", 57.2, 62.2, 20.0, 25.0, 4.6, 5.15, "led", 0.15))
    parts.append(box("INT_S3_Reg", 36.0, 42.0, 20.0, 25.0, 4.6, 5.9, "chip", 0.2))
    return parts

# ----------------------------------------------------------------------------
# power board (59.5 x 25.8) with DC jack and removed green terminal
# ----------------------------------------------------------------------------
def make_power():
    parts = []
    parts.append(box("INT_PWR_PCB", 2.0, 61.5, 7.1, 32.9, 12.9, 14.5, "pcb2", 0.35))
    # female headers underneath
    for y0,y1 in [(6.95,9.45),(30.55,33.05)]:
        parts.append(box("INT_PWR_FHDR", 10.0, 58.0, y0, y1, 10.45, 12.9, "plastic", 0.15))
        for i in range(19):
            x = 11.0 + i*2.54
            if x > 57: break
            parts.append(box("INT_PWR_Sock", x-0.7, x+0.7, (y0+y1)/2-0.7, (y0+y1)/2+0.7, 10.4, 10.55, "usb_dark", 0.05))
    # DC jack body + barrel (model coordinates; the whole board is rotated after)
    parts.append(box("INT_JackBody", 2.0, 16.0, 12.0, 21.0, 14.5, 25.4, "plastic", 0.5))
    parts.append(cylx("INT_JackBarrel", 4.0, 0.8, 8.0, 16.5, 20.0, "plastic", 32))
    parts.append(cylx("INT_JackPin", 1.05, 0.75, 5.0, 16.5, 20.0, "metal", 24))
    parts.append(cylx("INT_JackRim", 4.35, 0.8, 2.0, 16.5, 20.0, "plastic2", 32))
    # removed green terminal: bare pads + solder bumps
    for yc in (26.0, 29.0):
        parts.append(box("INT_TermPad", 3.2, 7.6, yc-1.8, yc+1.8, 14.48, 14.7, "gold", 0.08))
        parts.append(cylz("INT_Solder", 1.0, 5.4, yc, 14.6, 15.35, "metal", 20))
    # regulators, caps, LEDs
    parts.append(box("INT_Reg1", 20.0, 27.0, 10.5, 16.5, 14.5, 17.8, "chip", 0.25))
    parts.append(box("INT_Reg2", 20.0, 27.0, 24.0, 30.0, 14.5, 17.8, "chip", 0.25))
    for x,y in [(33.0,12.0),(33.0,26.0),(40.0,12.0),(40.0,26.0)]:
        parts.append(cylz("INT_Cap", 3.3, x, y, 14.5, 21.3, "plastic2", 32))
    for x,y in [(46.0,12.0),(49.0,12.0),(52.0,12.0)]:
        parts.append(box("INT_PwrLED", x, x+1.4, y-1.4, y+1.4, 14.5, 15.1, "led", 0.1))
    # small SMD bits
    for x in range(45, 58, 3):
        parts.append(box("INT_SMD", x, x+1.6, 25.0, 28.0, 14.5, 15.1, "chip", 0.08))
    # current assembly: power board turned 180 degrees so jack/terminal are on the USB face
    for o in parts:
        for v in o.data.vertices:
            v.co.x, v.co.y = 76.0 - v.co.x, 40.0 - v.co.y
        o.data.update()
    return parts

# ----------------------------------------------------------------------------
# MR30 female in the panel + clamp + wires
# ----------------------------------------------------------------------------
def make_mr30():
    parts = []
    # body front at 0.8 (0.8 mm below the outer face), 13.4 long + 2 mm boot
    body = box("INT_MR30_Body", 0.8, 14.2, 14.05, 25.95, 19.55, 24.45, "yellow", 0.55)
    parts.append(body)
    parts.append(box("INT_MR30_Boot", 14.2, 16.2, 14.25, 25.75, 19.75, 24.25, "plastic", 0.45))
    # face insert + 3 gold sockets (leave a visible yellow rim)
    face = yzslot("INT_MR30_Face", 0.76, 0.82, 15.0, 25.0, 20.2, 23.8, 0.8, "usb_dark")
    parts.append(face)
    for yc in (16.5, 20.0, 23.5):
        parts.append(cylx("INT_MR30_Socket", 1.55, 0.74, 1.05, yc, 22.0, "gold", 28))
        parts.append(cylx("INT_MR30_Hole", 0.95, 0.72, 1.6, yc, 22.0, "usb_dark", 24))
    return parts

def make_wires():
    parts = []
    # 12 V / GND: rear MR30 -> front terminal pads (long run over the power board)
    parts.append(curve("INT_Wire12", [(16.3,16.5,22.0),(26.0,17.5,22.5),(44.0,16.0,22.5),
                                      (60.0,15.0,18.5),(68.6,14.0,15.2)], 0.55, "red"))
    parts.append(curve("INT_WireGND", [(16.3,20.0,22.0),(27.0,20.5,22.5),(45.0,19.0,22.5),
                                       (61.0,12.5,17.5),(68.6,11.0,15.2)], 0.55, "black"))
    # DIN: rear MR30 -> S3 GPIO18 near the front-left header
    parts.append(curve("INT_WireDIN", [(16.3,23.5,22.0),(30.0,27.0,22.5),(52.0,30.0,20.0),
                                       (64.0,18.0,14.0),(70.0,9.0,10.0),(70.0,4.8,8.0)], 0.55, "white"))
    return parts

# ----------------------------------------------------------------------------
# clamp screws, lid screws
# ----------------------------------------------------------------------------
def make_screws():
    parts = []
    # 2 x M2.5 clamp screws (top cover is snap-fit, no screws)
    for y in (12.0, 28.5):
        parts.append(cylz("INT_ClampScrew", 2.25, 5.0, y, 26.6, 28.3, "brass", 32))
    return parts

# ----------------------------------------------------------------------------
# external cables
# ----------------------------------------------------------------------------
def make_dc_plug():
    parts = []
    parts.append(cylx("INT_DC_Shell", 4.4, 75.5, 86.0, 23.5, 20.0, "black", 40))
    parts.append(cylx("INT_DC_Barrel", 2.55, 76.0, 69.0, 23.5, 20.0, "metal", 32))
    parts.append(cylx("INT_DC_Grip", 3.4, 85.5, 91.5, 23.5, 20.0, "black", 32))
    parts.append(curve("INT_DC_Cable", [(86.0,23.5,20.0),(86.0,38.0,20.0),(88.0,48.0,14.0),(94.0,56.0,4.0),(106.0,62.0,1.6)], 2.2, "black"))
    return parts

def make_mr30_male():
    parts = []
    # mated male: body ends at x=-12.6, boot, cable
    parts.append(box("INT_MR30M_Body", -12.6, 0.85, 14.05, 25.95, 19.55, 24.45, "yellow", 0.55))
    parts.append(box("INT_MR30M_Boot", -15.8, -12.6, 14.25, 25.75, 19.75, 24.25, "plastic", 0.5))
    for yc in (16.5, 20.0, 23.5):
        parts.append(cylx("INT_MR30M_Pin", 0.9, -0.2, 1.9, yc, 22.0, "gold", 20))
    parts.append(curve("INT_MR30_Cable", [(-15.8,20.0,22.0),(-22.0,25.0,16.0),(-33.0,31.0,8.0),(-46.0,38.0,2.2),(-62.0,44.0,1.6)], 2.6, "black"))
    return parts

def make_usb_plug(y=13.65):
    parts = []
    parts.append(box("INT_USB_PlugTip", 72.0, 79.6, y-3.1, y+3.1, 5.6, 7.2, "metal", 0.7))
    parts.append(box("INT_USB_PlugBody", 79.4, 88.8, y-4.4, y+4.4, 3.4, 9.6, "black", 2.0))
    parts.append(cylx("INT_USB_Boot", 2.6, 88.6, 93.0, y, 6.5, "black", 24))
    parts.append(curve("INT_USB_Cable", [(93.0,y,6.5),(103.0,y-2.0,2.0),(116.0,y-10.0,-0.8),(130.0,y-20.0,-0.8)], 2.2, "black"))
    return parts

# ----------------------------------------------------------------------------
def build_internals():
    mats()
    parts = []
    parts += make_s3()
    parts += make_power()
    parts += make_mr30()
    parts += make_wires()
    parts += make_screws()
    parts += make_dc_plug()
    parts += make_mr30_male()
    parts += make_usb_plug()
    return parts
