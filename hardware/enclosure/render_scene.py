"""Render the enclosure.  Run with:
   Blender --background --factory-startup --python render_scene.py -- hero
Views: hero, rear, front, exploded, all
"""
import bpy, bmesh, math, os, sys
from mathutils import Vector, Matrix
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_enclosure as B
import internals as I

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "renders")
os.makedirs(OUT, exist_ok=True)

# ----------------------------------------------------------------------------
def open_scene():
    bpy.ops.wm.open_mainfile(filepath=os.path.join(HERE, "piano_glint_enclosure.blend"))
    I.build_internals()
    fc = bpy.data.objects.get("FitCheck_2mm_Wall")
    if fc:
        fc.hide_render = True
        fc.hide_viewport = True
    return bpy.context.scene

def srgb(c):
    return tuple(pow(x, 2.2) for x in c)

def plastic(name, color, rough=0.45, metallic=0.0, bump=0.015, scale=650):
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; bsdf = nt.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*srgb(color), 1)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metallic
    if "Specular IOR Level" in bsdf.inputs:
        bsdf.inputs["Specular IOR Level"].default_value = 0.32
    if bump > 0:
        tex = nt.nodes.new("ShaderNodeTexNoise"); tex.inputs["Scale"].default_value = scale
        tex.inputs["Detail"].default_value = 2.0
        tex.inputs["Roughness"].default_value = 0.6
        bmp = nt.nodes.new("ShaderNodeBump"); bmp.inputs["Strength"].default_value = bump
        bmp.inputs["Distance"].default_value = 0.02
        nt.links.new(tex.outputs["Fac"], bmp.inputs["Height"])
        nt.links.new(bmp.outputs["Normal"], bsdf.inputs["Normal"])
    return m

def assign_materials():
    case = plastic("Case_Graphite", (0.265, 0.270, 0.280), 0.60, 0, 0.012, 750)
    lid  = plastic("Lid_Graphite", (0.285, 0.290, 0.300), 0.58, 0, 0.010, 700)
    clamp = plastic("Clamp_Graphite", (0.25, 0.255, 0.265), 0.62, 0, 0.012, 750)
    for n, m in [("PianoGlint_Base", case), ("PianoGlint_Lid", lid),
                 ("MR30_Clamp_Base", clamp), ("MR30_Clamp_Cap", clamp)]:
        o = bpy.data.objects.get(n)
        if o:
            o.data.materials.clear(); o.data.materials.append(m)
    # MR30 body: matte amber, not bright gold
    ym = bpy.data.materials.get("MR30_Yellow")
    if ym:
        yb = ym.node_tree.nodes["Principled BSDF"]
        yb.inputs["Base Color"].default_value = (*srgb((0.74, 0.43, 0.055)), 1)
        yb.inputs["Roughness"].default_value = 0.46
    # dark bronze hardware
    br = bpy.data.materials.get("Brass_Screw")
    if br:
        b = br.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = (*srgb((0.025, 0.025, 0.027)), 1)
        b.inputs["Metallic"].default_value = 0.0
        b.inputs["Roughness"].default_value = 0.82
        if "Specular IOR Level" in b.inputs:
            b.inputs["Specular IOR Level"].default_value = 0.12

def make_cove():
    R1, HC, H = 430.0, 190.0, 650.0
    R2 = R1 + HC
    prof = [(0,0),(150,0),(300,0),(R1,0)]
    for t in range(0, 91, 5):
        a = math.radians(t)
        prof.append((R1 + HC*math.sin(a), HC - HC*math.cos(a)))
    prof.append((R2, H))
    seg = 192
    bm = bmesh.new()
    rings = []
    center = Vector((38,20,0))
    for r,z in prof:
        ring=[]
        for i in range(seg):
            th = 2*math.pi*i/seg
            ring.append(bm.verts.new((center.x + r*math.cos(th), center.y + r*math.sin(th), z)))
        rings.append(ring)
    for j in range(len(prof)-1):
        for i in range(seg):
            i2=(i+1)%seg
            bm.faces.new((rings[j][i], rings[j][i2], rings[j+1][i2], rings[j+1][i]))
    bm.faces.new(list(reversed(rings[0])))
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    me = bpy.data.meshes.new("Cove"); bm.to_mesh(me); bm.free()
    for poly in me.polygons:
        poly.use_smooth = True
    ob = bpy.data.objects.new("Cove", me); bpy.context.collection.objects.link(ob)
    m = bpy.data.materials.new("Cove"); m.use_nodes=True
    nt=m.node_tree; bsdf=nt.nodes["Principled BSDF"]
    tc=nt.nodes.new("ShaderNodeTexCoord"); sep=nt.nodes.new("ShaderNodeSeparateXYZ")
    ramp=nt.nodes.new("ShaderNodeValToRGB")
    nt.links.new(tc.outputs["Object"], sep.inputs["Vector"])
    nt.links.new(sep.outputs["Z"], ramp.inputs["Fac"])
    cr=ramp.color_ramp
    cr.elements[0].position=0.0; cr.elements[0].color=(*srgb((0.55,0.53,0.50)),1)
    cr.elements[1].position=0.36; cr.elements[1].color=(*srgb((0.40,0.39,0.37)),1)
    e=cr.elements.new(0.72); e.color=(*srgb((0.28,0.28,0.285)),1)
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value=0.62
    ob.data.materials.append(m)
    return ob

def add_lights():
    def area(name, loc, target, size, energy, color):
        bpy.ops.object.light_add(type='AREA', location=loc)
        l=bpy.context.object; l.name=name; l.data.shape='SQUARE'; l.data.size=size
        l.data.energy=energy; l.data.color=color
        d=Vector(target)-Vector(loc); l.rotation_euler=d.to_track_quat('-Z','Y').to_euler()
        return l
    area("Key", (130, -90, 160), (38,20,14), 190, 260000, (1.0,0.97,0.93))
    area("Fill", (195, 135, 100), (38,20,16), 180, 300000, (0.84,0.89,1.0))
    area("Rim", (-105, -55, 120), (38,20,20), 100, 160000, (1.0,0.94,0.87))
    area("Top", (38, 20, 250), (38,20,10), 220, 30000, (1.0,0.98,0.95))
    area("Front", (230, 20, 40), (38,20,14), 120, 180000, (1.0,0.97,0.92))
    area("Backdrop", (38, 300, 120), (38,600,100), 300, 320000, (1.0,0.96,0.9))
    area("RearKey", (-150, 100, 90), (0,25,20), 110, 160000, (1.0,0.95,0.9))
    area("RearFill", (-90, -45, 45), (0,10,18), 80, 60000, (0.85,0.9,1.0))
    # soft cyclorama wash, one per side, aimed at the wall (not the box)

def add_camera(name, loc, look, lens=60, fstop=None):
    bpy.ops.object.camera_add(location=loc)
    c=bpy.context.object; c.name=name
    c.rotation_euler=(Vector(look)-Vector(loc)).to_track_quat('-Z','Y').to_euler()
    c.data.lens=lens; c.data.sensor_width=36
    if fstop:
        c.data.dof.use_dof=True; c.data.dof.focus_distance=(Vector(look)-Vector(loc)).length
        c.data.dof.aperture_fstop=fstop
    return c

def setup_render(sc, res=(1200,900), samples=64):
    sc.render.engine='CYCLES'; sc.cycles.device='CPU'
    sc.cycles.samples=samples; sc.cycles.use_denoising=True
    sc.cycles.max_bounces=8; sc.cycles.diffuse_bounces=4; sc.cycles.glossy_bounces=4
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.resolution_percentage=100
    sc.render.film_transparent=False
    sc.render.image_settings.file_format='PNG'
    sc.view_settings.view_transform='AgX'
    sc.view_settings.look='AgX - Medium High Contrast'
    sc.view_settings.exposure=0.22
    w=bpy.data.worlds.new("World"); sc.world=w; w.use_nodes=True
    w.node_tree.nodes["Background"].inputs[0].default_value=(*srgb((0.055,0.052,0.05)),1)
    w.node_tree.nodes["Background"].inputs[1].default_value=1.0

def show(names, visible):
    for n in names:
        o=bpy.data.objects.get(n)
        if o: o.hide_render = not visible

def move_parts(prefixes, dz):
    for o in bpy.data.objects:
        if any(o.name.startswith(p) for p in prefixes):
            o.location.z += dz

def main():
    which = sys.argv[-1] if '--' in sys.argv else 'hero'
    sc = open_scene()
    assign_materials()
    make_cove()
    add_lights()
    setup_render(sc, (1100,850), 56)
    lid = bpy.data.objects["PianoGlint_Lid"]
    # default: all internals visible
    if which in ('hero','all'):
        lid.hide_render=False
        for o in bpy.data.objects:
            if o.name.startswith(("INT_MR30M_","INT_MR30_Cable","INT_DC_","INT_Wire","INT_PWR_")):
                o.hide_render=True
        cam=add_camera("Hero",(180,140,100),(38,20,15),55)
        sc.camera=cam
        sc.render.filepath=os.path.join(OUT,"hero.png")
        bpy.ops.render.render(write_still=True)
        print("hero done")
    if which in ('rear','all'):
        lid.hide_render=False
        # unplug the LED connector so the panel socket is visible
        for o in bpy.data.objects:
            if o.name.startswith(("INT_MR30M_","INT_MR30_Cable")):
                o.hide_render=True
        cam=add_camera("Rear",(-125,95,70),(30,22,18),62)
        sc.camera=cam
        sc.render.filepath=os.path.join(OUT,"rear.png")
        bpy.ops.render.render(write_still=True)
        print("rear done")
    if which in ('front','all'):
        lid.hide_render=False
        cam=add_camera("Front",(195,30,36),(50,20,16),55)
        sc.camera=cam
        sc.render.filepath=os.path.join(OUT,"front.png")
        bpy.ops.render.render(write_still=True)
        print("front done")
    if which in ('exploded','all'):
        lid.hide_render=False
        # hide cables and the male connector for a clean exploded view
        for o in bpy.data.objects:
            if o.name.startswith(("INT_Wire","INT_USB_Cable","INT_USB_Plug","INT_USB_Boot",
                                  "INT_DC_","INT_MR30_Cable","INT_MR30M_")):
                o.hide_render=True
        move_parts(["PianoGlint_Lid","INT_Screw"], 52)
        for o in bpy.data.objects:
            if o.name.startswith("INT_PWR_"):
                o.location.y += 55.0
                o.location.z += 6.0
        cam=add_camera("Exploded",(205,195,155),(35,25,32),50)
        sc.camera=cam
        sc.render.filepath=os.path.join(OUT,"exploded.png")
        bpy.ops.render.render(write_still=True)
        print("exploded done")

if __name__ == "__main__":
    main()
