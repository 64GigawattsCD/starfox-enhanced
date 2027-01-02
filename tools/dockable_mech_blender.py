"""Background Blender review of the exact source/native chassis triangles.
Run with the global blender-direct/run.py; --output and --render own fresh paths.
"""
import bpy
import sys
from pathlib import Path
from mathutils import Vector
sys.path.insert(0,str(Path(__file__).resolve().parent))
from generate_dockable_mech import load
model,triangles=load()
bpy.ops.object.select_all(action='SELECT');bpy.ops.object.delete(use_global=False)
# Engine +Y down/+Z forward becomes Blender +Z up/+Y forward.
points=[(x,z,-y) for x,y,z in model['vertices']]
mesh=bpy.data.meshes.new('Native chassis triangles');mesh.from_pydata(points,[],[t[0] for t in triangles]);mesh.update()
body=bpy.data.objects.new(model['name'],mesh);bpy.context.collection.objects.link(body)
colours=[(.62,.66,.73,1),(.28,.32,.38,1),(.07,.08,.1,1),(.1,.24,.56,1),(.12,.85,.85,1)]
for name,colour in zip(model['materials'],colours):
    material=bpy.data.materials.new(name);material.diffuse_color=colour;mesh.materials.append(material)
for polygon,triangle in zip(mesh.polygons,triangles):polygon.material_index=triangle[2]
body['source']='assets/models/dockable_mech/chassis.json';body['collision_half_extent']=[32,104,32]
body['core_socket_engine']=[0,-152,0];body['core_egress_engine']=[0,-224,0]
bpy.ops.object.camera_add(location=(310,430,240));camera=bpy.context.object
camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler();camera.data.type='ORTHO';camera.data.ortho_scale=290
scene=bpy.context.scene;scene.camera=camera;scene.render.engine='BLENDER_WORKBENCH'
scene.display.shading.light='STUDIO';scene.display.shading.color_type='MATERIAL';scene.display.shading.show_shadows=True
scene.display.shading.show_cavity=True;scene.display.shading.cavity_type='BOTH';scene.display.shading.background_type='WORLD'
scene.world.color=(.025,.025,.035);scene.render.resolution_x=768;scene.render.resolution_y=768;scene.render.resolution_percentage=100
scene.view_settings.view_transform='Standard';scene.render.film_transparent=False
print('Original chassis imported:',len(mesh.vertices),'vertices',len(mesh.polygons),'triangles')
