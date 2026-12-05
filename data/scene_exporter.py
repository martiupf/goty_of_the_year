import bpy
from bpy import context
from bpy_extras.io_utils import axis_conversion
import os
import shutil

# 1. Nombre del archivo .scene (sin extensión)
map_name = "arena_circular"

# Carpeta donde está guardado el archivo .blend
blend_dir = bpy.path.abspath("//")
if not blend_dir:
    raise RuntimeError("Guarda primero el archivo .blend antes de ejecutar el script.")

filepath = os.path.join(blend_dir, f"{map_name}.scene")

# Deseleccionar todos los objetos
bpy.ops.object.select_all(action='DESELECT')

export_scale = 1.0

# Eliminar carpeta scene anterior si existe en blend_dir
scene_abs_dir = os.path.join(blend_dir, "scene")
if os.path.exists(scene_abs_dir):
    shutil.rmtree(scene_abs_dir)

with open(filepath, 'w') as f:
    f.write("#NAME MODEL\n")

    for obj in context.visible_objects:
        if obj.type == 'MESH':
            folderpath = f"scene/{obj.data.name}/"
            obj_abs_folderpath = os.path.join(blend_dir, folderpath)
            name = obj.data.name + ".obj"

            os.makedirs(obj_abs_folderpath, exist_ok=True)

            obj.select_set(True)
            print("Exportando:", folderpath + name)

            original_mat = obj.matrix_world.copy()
            obj.matrix_world.identity()

            bpy.ops.wm.obj_export(
                filepath=os.path.join(obj_abs_folderpath, name),
                filter_glob="*.obj;*.mtl",
                path_mode="COPY",
                export_selected_objects=True,
                export_triangulated_mesh=True,
                global_scale=export_scale
            )

            obj.matrix_world = original_mat.copy()
            obj.select_set(False)

        elif obj.type == 'EMPTY':
            folderpath = ""
            name = obj.name
        else:
            continue

        original_mat = obj.matrix_world.copy()
        f.write(folderpath + name + " ")

        round_val = 5
        correction_matrix = axis_conversion(to_forward='-Z', to_up='Y').to_4x4()
        correction_matrix_inv = correction_matrix.inverted()
        original_mat = correction_matrix @ original_mat @ correction_matrix_inv

        vals = [
            original_mat[0][0], original_mat[1][0], original_mat[2][0], original_mat[3][0],
            original_mat[0][1], original_mat[1][1], original_mat[2][1], original_mat[3][1],
            original_mat[0][2], original_mat[1][2], original_mat[2][2], original_mat[3][2],
            original_mat[0][3] * export_scale, original_mat[1][3] * export_scale, original_mat[2][3] * export_scale, original_mat[3][3]
        ]
        f.write(",".join(str(round(v, round_val)) for v in vals) + "\n")

print("Mapa guardado en:", filepath)