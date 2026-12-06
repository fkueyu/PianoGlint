"""Section render at y = 26.35 (through the right USB-C port and the MR30)."""
import bpy, bmesh, math, os, sys
from mathutils import Vector
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_enclosure as B
import internals as I
import render_scene as R

HERE=os.path.dirname(os.path.abspath(__file__)); OUT=os.path.join(HERE,"renders")
SEC_Y=20.0

def cut_fill(ob, mat):
    # world-space objects; apply transforms first
    B.deselect()
    bpy.context.view_layer.objects.active=ob
    ob.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    ob.select_set(False)
    me=ob.data
    # material slot for cut faces
    if mat.name not in [m.name for m in me.materials if m]:
        me.materials.append(mat)
    sec_idx=len(me.materials)-1
    bm=bmesh.new(); bm.from_mesh(me)
    geom=bm.verts[:]+bm.edges[:]+bm.faces[:]
    res=bmesh.ops.bisect_plane(bm, geom=geom, dist=1e-5,
        plane_co=(0,SEC_Y,0), plane_no=(0,1,0),
        clear_inner=True, clear_outer=False)
    # cut boundary edges -> fill
    edges=[e for e in bm.edges if e.is_boundary]
    fres=bmesh.ops.holes_fill(bm, edges=edges, sides=0)
    newfaces=fres.get('faces',[])
    for f in newfaces:
        f.material_index=sec_idx
        if f.normal.y > 0:
            bmesh.ops.reverse_faces(bm, faces=[f])
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(me); bm.free()
    me.update()

def main():
    sc=R.open_scene()
    R.assign_materials()
    R.make_cove()
    R.add_lights()
    R.setup_render(sc, (1400,760), 72)
    # keep only the assembly, hide cables/plugs
    for o in bpy.data.objects:
        if o.name.startswith(("INT_Wire","INT_USB_","INT_DC_","INT_MR30M_","INT_MR30_Cable")):
            o.hide_render=True
    bpy.data.objects['FitCheck_2mm_Wall'].hide_render=True
    # section material (warm sand)
    sec=R.plastic("Section_Cut",(0.62,0.54,0.40),0.62,0,0.0,1)
    for o in list(bpy.data.objects):
        if o.type=='MESH' and not o.hide_render and o.name not in ('Cove',):
            cut_fill(o, sec)
    # remove cut-away cable objects entirely
    # camera: orthographic from the front (-Y) looking at the cut face
    bpy.ops.object.camera_add(location=(38,-180,18))
    cam=bpy.context.object
    cam.rotation_euler=(Vector((38,SEC_Y,18))-cam.location).to_track_quat('-Z','Y').to_euler()
    cam.data.type='ORTHO'; cam.data.ortho_scale=98
    sc.camera=cam
    # section key from camera side
    bpy.ops.object.light_add(type='AREA', location=(38,-150,80))
    l=bpy.context.object; l.data.size=130; l.data.energy=300000; l.data.color=(1,0.97,0.93)
    d=Vector((38,SEC_Y,18))-l.location; l.rotation_euler=d.to_track_quat('-Z','Y').to_euler()
    sc.render.filepath=os.path.join(OUT,"section.png")
    bpy.ops.render.render(write_still=True)
    print("section done")

if __name__=="__main__":
    main()
