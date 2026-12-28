"""Install as a legacy add-on, or run in Blender's Text Editor for this session."""
bl_info = {"name": "NMN Plant OBJ", "version": (0, 5, 2), "blender": (4, 0, 0),
           "category": "Import-Export", "location": "File > Export"}

import bpy
from bpy_extras.io_utils import ExportHelper


class NMN_OT_export_plant(bpy.types.Operator, ExportHelper):
    bl_idname = "export_scene.nmn_plant_obj"
    bl_label = "NMN Plant OBJ"
    filename_ext = ".obj"

    def execute(self, context):
        if not any(o.type == 'MESH' for o in context.selected_objects):
            self.report({'ERROR'}, "Select the plant mesh objects first")
            return {'CANCELLED'}
        return bpy.ops.wm.obj_export(
            filepath=self.filepath, export_selected_objects=True, apply_modifiers=True,
            export_triangulated_mesh=True, export_materials=True, export_normals=True,
            export_colors=True, export_uv=True, forward_axis='NEGATIVE_Y', up_axis='Z')


def menu(self, context):
    self.layout.operator(NMN_OT_export_plant.bl_idname, text="NMN Plant OBJ (.obj)")


def register():
    bpy.utils.register_class(NMN_OT_export_plant)
    bpy.types.TOPBAR_MT_file_export.append(menu)


def unregister():
    bpy.types.TOPBAR_MT_file_export.remove(menu)
    bpy.utils.unregister_class(NMN_OT_export_plant)


if __name__ == '__main__':
    register()
