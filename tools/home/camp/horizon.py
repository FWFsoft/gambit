"""The far mountains' depth, which backdrop.py paints over: horizon.exr."""

import bpy

import rig
from places import WORK

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.view_layer.lightgroups.add(name="night")
rig.sky()
rig.camera().data.dof.use_dof = False
rig.ridge(62, 4.0, 9.0, (0.020, 0.024, 0.050), 3)
rig.ridge(48, 1.5, 6.0, (0.010, 0.012, 0.028), 11)
rig.settings(3840, 2160, 4)
rig.multilayer(str(WORK / "horizon.exr"))
