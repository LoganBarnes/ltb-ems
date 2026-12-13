"""Builds the first scene in Blender and exports it as glTF.

Writes `res/scenes/first_scene.blend` (open it in Blender to edit the scene by hand) and
`res/scenes/first_scene.glb` (what the renderer loads). Run with
`uv run python build_scene.py`, which uses Blender as a Python module (bpy). To export a
hand-edited .blend instead, run `uv run python build_scene.py --export-only`.

Conventions the loader (`src/ltb/ems/gltf_scene.cpp`) relies on:
- Meters, Z up in Blender (the exporter converts to glTF's Y up).
- Every material has a custom property `ems_material`: a material id from `res/materials`, or
  `emitter` (a black surface). Optional:
  - `ems_roughness`: GGX alpha in visible light (metals and glass; smoother at long
    wavelengths).
  - `ems_temperature_k`: what it glows at (default 293.15 K, room temperature).
  - Emitters: `ems_emitter_spectrum`, one of `fl2`, `fl11`, `d65` or `a` (CIE lamps, visible
    light only, with `ems_luminance_cd_m2`); `xray_tube` (`ems_power_w` of X-rays,
    `ems_tube_kv`); `magnetron` or `fm` (`ems_power_w`, `ems_frequency_mhz`,
    `ems_bandwidth_mhz`). Powered emitters radiate their power evenly from their surface.
  - Perforated metal (a microwave door's screen): `ems_mesh_opening_m`,
    `ems_mesh_open_fraction` and `ems_mesh_thickness_m`. Wavelengths below twice the opening
    pass through the holes; longer ones see solid metal.
- Meshes are closed, with outward normals (the renderer tells entering from leaving by them).
- A sun light sets the sun's direction; cameras are the starting views.

Layout (x east, y north): a hospital room (x 0-5 m) and a break room (x 5-9 m), 4 m deep and
3 m high, joined by a door. The break room's south wall has a window looking out on a radio
tower 150 m away.
"""

import argparse
import math
from pathlib import Path

import bpy  # Must come first: it makes Blender's other modules importable.
import bmesh  # noqa: E402
from mathutils import Vector  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
BLEND_PATH = ROOT / "res" / "scenes" / "first_scene.blend"
GLB_PATH = ROOT / "res" / "scenes" / "first_scene.glb"

ROOM_HEIGHT = 3.0
DEPTH = 4.0
EXTERIOR_WALL = 0.2
PARTITION = 0.12


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = "METRIC"


MATERIALS = {}


def material(name, ems_material, color, roughness=None, temperature=None, emitter=None, mesh=None):
    """A Blender material tagged with the library material the renderer uses.

    `emitter` is a dict of the emitter's properties without the `ems_` prefix (for example
    `{"emitter_spectrum": "fl11", "luminance_cd_m2": 6000.0}`); `mesh` is (opening in m, open
    fraction, thickness in m).
    """
    if name in MATERIALS:
        return MATERIALS[name]
    result = bpy.data.materials.new(name)
    result.diffuse_color = (*color, 1.0)  # Viewport color only.
    result["ems_material"] = ems_material
    if roughness is not None:
        result["ems_roughness"] = roughness
    if temperature is not None:
        result["ems_temperature_k"] = temperature
    for key, value in (emitter or {}).items():
        result[f"ems_{key}"] = value
    if mesh is not None:
        result["ems_mesh_opening_m"], result["ems_mesh_open_fraction"], result["ems_mesh_thickness_m"] = mesh
    MATERIALS[name] = result
    return result


def finish(obj, mat, collection):
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    for other in obj.users_collection:
        other.objects.unlink(obj)
    collection.objects.link(obj)
    return obj


def collection(name):
    result = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(result)
    return result


def box(name, mat, coll, minimum, maximum, rotation_z=0.0):
    """An axis-aligned box from `minimum` to `maximum` corners (meters)."""
    minimum, maximum = Vector(minimum), Vector(maximum)
    size = maximum - minimum
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = (minimum + maximum) * 0.5
    obj.scale = size
    obj.rotation_euler = (0.0, 0.0, rotation_z)
    return finish(obj, mat, coll)


def cylinder(name, mat, coll, center, radius, height, axis="Z", segments=24):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=radius, radius2=radius, depth=height)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = center
    # `axis` is the direction the cylinder runs along.
    obj.rotation_euler = {"Z": (0.0, 0.0, 0.0), "X": (0.0, math.pi / 2, 0.0), "Y": (math.pi / 2, 0.0, 0.0)}[axis]
    return finish(obj, mat, coll)


def sphere(name, mat, coll, center, radius, scale=(1.0, 1.0, 1.0)):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=24, v_segments=12, radius=radius)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = center
    obj.scale = scale
    return finish(obj, mat, coll)


def strut(name, mat, coll, start, end, radius):
    """A thin cylinder from `start` to `end` (tower members)."""
    start, end = Vector(start), Vector(end)
    direction = end - start
    obj = cylinder(name, mat, coll, (start + end) * 0.5, radius, direction.length, segments=6)
    obj.rotation_mode = "QUATERNION"
    obj.rotation_quaternion = Vector((0.0, 0.0, 1.0)).rotation_difference(direction.normalized())
    return obj


def mug(name, glass, water, coll, center, radius=0.04, height=0.1, wall=0.004):
    """A glass tumbler (a closed shell with a bottom) holding water, with a small gap between
    them so each surface separates its material from air."""
    x, y, z = center
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    segments = 32
    # Outer wall, rim, inner wall and the inner and outer bottoms, as one closed solid.
    rings = [(radius, 0.0), (radius, height), (radius - wall, height), (radius - wall, wall)]
    verts = []
    for ring_radius, ring_z in rings:
        ring = []
        for i in range(segments):
            angle = 2.0 * math.pi * i / segments
            ring.append(bm.verts.new((ring_radius * math.cos(angle), ring_radius * math.sin(angle), ring_z)))
        verts.append(ring)
    for a, b in zip(verts, verts[1:]):
        for i in range(segments):
            j = (i + 1) % segments
            bm.faces.new((a[i], a[j], b[j], b[i]))
    bm.faces.new(list(reversed(verts[0])))  # Outer bottom.
    bm.faces.new(verts[3])  # Inner bottom.
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = (x, y, z)
    finish(obj, glass, coll)
    gap = 0.0005
    water_height = 0.7 * (height - wall)
    cylinder(f"{name} water", water, coll, (x, y, z + wall + gap + water_height * 0.5), radius - wall - gap, water_height, segments=32)


def wall_with_opening(name, mat, coll, axis, fixed_min, fixed_max, along_min, along_max, opening):
    """A wall along x (`axis` "x") or y from along_min to along_max, its thickness from
    fixed_min to fixed_max, with an opening (along_low, along_high, z_low, z_high) cut out as
    four boxes around it."""
    low, high, z_low, z_high = opening
    pieces = [
        (along_min, low, 0.0, ROOM_HEIGHT),
        (high, along_max, 0.0, ROOM_HEIGHT),
        (low, high, 0.0, z_low),
        (low, high, z_high, ROOM_HEIGHT),
    ]
    for index, (a0, a1, z0, z1) in enumerate(pieces):
        if a1 - a0 <= 1e-6 or z1 - z0 <= 1e-6:
            continue
        if axis == "x":
            box(f"{name} {index}", mat, coll, (a0, fixed_min, z0), (a1, fixed_max, z1))
        else:
            box(f"{name} {index}", mat, coll, (fixed_min, a0, z0), (fixed_max, a1, z1))


def build():
    reset()
    concrete = material("concrete", "concrete", (0.5, 0.5, 0.48))
    drywall = material("drywall", "drywall", (0.85, 0.85, 0.82))
    vinyl = material("vinyl floor", "vinyl_tile", (0.8, 0.8, 0.78))
    glass = material("window glass", "window_glass", (0.7, 0.8, 0.8), roughness=0.0)
    aluminum = material("brushed aluminum", "aluminum", (0.8, 0.8, 0.82), roughness=0.25)
    steel = material("steel", "steel", (0.55, 0.55, 0.58), roughness=0.35)
    painted_steel = material("microwave steel", "steel", (0.6, 0.6, 0.62), roughness=0.15)
    lead = material("lead", "lead", (0.4, 0.4, 0.45), roughness=0.5)
    copper = material("copper", "copper", (0.8, 0.5, 0.3), roughness=0.2)
    wood = material("pine", "wood", (0.7, 0.55, 0.35))
    cotton = material("cotton", "cotton", (0.9, 0.9, 0.88))
    plastic = material("plastic", "polyethylene", (0.9, 0.9, 0.9))
    # Temperatures: skin is ~34 C, the body inside 37 C; lamp diffusers run warm (~40 C);
    # the water was just heated; sunlit pavement is ~37 C.
    hot_water = material("hot water", "water", (0.6, 0.7, 0.9), roughness=0.0, temperature=330.0)
    sunlit_concrete = material("sunlit concrete", "concrete", (0.55, 0.55, 0.5), temperature=310.0)
    skin = material("skin", "skin", (0.85, 0.65, 0.55), temperature=307.0)
    muscle = material("muscle", "muscle", (0.6, 0.2, 0.2), temperature=310.0)
    bone = material("bone", "bone", (0.9, 0.9, 0.8), temperature=310.0)
    lamp_temperature = 313.0
    hospital_light = material("hospital lamp", "emitter", (1.0, 1.0, 1.0), temperature=lamp_temperature, emitter={"emitter_spectrum": "fl11", "luminance_cd_m2": 6000.0})
    break_light = material("break room lamp", "emitter", (1.0, 1.0, 0.95), temperature=lamp_temperature, emitter={"emitter_spectrum": "fl2", "luminance_cd_m2": 6000.0})
    # Sources outside visible light. The X-ray tube's exit window gives 5 W of X-rays at
    # 80 kV (a radiography tube at ~1% efficiency); the magnetron 800 W at 2.45 GHz; the FM
    # transmitter 50 kW at 98.1 MHz (a large commercial station).
    xray_window = material("x-ray window", "emitter", (0.1, 0.1, 0.1), emitter={"emitter_spectrum": "xray_tube", "power_w": 5.0, "tube_kv": 80.0})
    magnetron = material("magnetron antenna", "emitter", (0.2, 0.2, 0.2), temperature=330.0, emitter={"emitter_spectrum": "magnetron", "power_w": 800.0, "frequency_mhz": 2450.0, "bandwidth_mhz": 10.0})
    fm_antenna = material("fm antenna", "emitter", (0.3, 0.3, 0.3), emitter={"emitter_spectrum": "fm", "power_w": 50000.0, "frequency_mhz": 98.1, "bandwidth_mhz": 0.2})
    # A microwave oven's door screen: 2 mm holes, 70% open, in 1 mm steel.
    door_screen = material("microwave door screen", "steel", (0.3, 0.3, 0.32), roughness=0.3, mesh=(0.002, 0.7, 0.001))

    building = collection("Building")
    hospital = collection("Hospital room")
    break_room = collection("Break room")
    outside = collection("Outside")

    width = 9.0
    t = EXTERIOR_WALL
    # Floor, ceiling and roof.
    box("floor slab", concrete, building, (-t, -t, -0.3), (width + t, DEPTH + t, -0.01))
    box("floor tiles", vinyl, building, (0.0, 0.0, -0.01), (width, DEPTH, 0.0))
    box("ceiling", drywall, building, (0.0, 0.0, ROOM_HEIGHT), (width, DEPTH, ROOM_HEIGHT + 0.02))
    box("roof slab", concrete, building, (-t, -t, ROOM_HEIGHT + 0.02), (width + t, DEPTH + t, ROOM_HEIGHT + 0.3))
    # Exterior walls: concrete; the break room's south wall has the window.
    window = (6.2, 8.2, 0.9, 2.2)
    box("west wall", concrete, building, (-t, -t, 0.0), (0.0, DEPTH + t, ROOM_HEIGHT))
    box("east wall", concrete, building, (width, -t, 0.0), (width + t, DEPTH + t, ROOM_HEIGHT))
    box("north wall", concrete, building, (0.0, DEPTH, 0.0), (width, DEPTH + t, ROOM_HEIGHT))
    box("hospital south wall", concrete, building, (0.0, -t, 0.0), (5.0, 0.0, ROOM_HEIGHT))
    wall_with_opening("break room south wall", concrete, building, "x", -t, 0.0, 5.0, width, window)
    # Drywall lining on the inside of the exterior walls (12.5 mm boards).
    board = 0.0125
    box("west lining", drywall, building, (0.0, 0.0, 0.0), (board, DEPTH, ROOM_HEIGHT))
    box("east lining", drywall, building, (width - board, 0.0, 0.0), (width, DEPTH, ROOM_HEIGHT))
    box("north lining", drywall, building, (board, DEPTH - board, 0.0), (width - board, DEPTH, ROOM_HEIGHT))
    box("hospital south lining", drywall, building, (board, 0.0, 0.0), (5.0 - PARTITION / 2, board, ROOM_HEIGHT))
    wall_with_opening("break room south lining", drywall, building, "x", 0.0, board, 5.0 + PARTITION / 2, width - board, window)
    # The window: a 6 mm pane in an aluminum frame.
    low, high, z_low, z_high = window
    frame = 0.05
    pane_y = -t * 0.5
    box("window pane", glass, building, (low + frame, pane_y - 0.003, z_low + frame), (high - frame, pane_y + 0.003, z_high - frame))
    for name, lo, hi in [
        ("bottom", (low, -t, z_low), (high, 0.0, z_low + frame)),
        ("top", (low, -t, z_high - frame), (high, 0.0, z_high)),
        ("left", (low, -t, z_low + frame), (low + frame, 0.0, z_high - frame)),
        ("right", (high - frame, -t, z_low + frame), (high, 0.0, z_high - frame)),
    ]:
        box(f"window frame {name}", aluminum, building, lo, hi)
    # The partition between the rooms (two drywall boards on studs, with a door), lead-lined
    # on the hospital side behind the X-ray machine.
    door = (1.5, 2.5, 0.0, 2.1)
    west, east = 5.0 - PARTITION / 2, 5.0 + PARTITION / 2
    wall_with_opening("partition west board", drywall, building, "y", west, west + board, 0.0, DEPTH, door)
    wall_with_opening("partition east board", drywall, building, "y", east - board, east, 0.0, DEPTH, door)
    door_low, door_high, _, door_top = door
    box("door jamb south", wood, building, (west + board, door_low - 0.02, 0.0), (east - board, door_low, door_top + 0.02))
    box("door jamb north", wood, building, (west + board, door_high, 0.0), (east - board, door_high + 0.02, door_top + 0.02))
    box("door header", wood, building, (west + board, door_low, door_top), (east - board, door_high, door_top + 0.02))
    box("lead lining", lead, hospital, (5.0 - PARTITION / 2 - 0.004, 2.6, 0.0), (5.0 - PARTITION / 2 - 0.001, DEPTH, 2.1))

    # Ceiling lamps: emissive diffusers just below the ceiling.
    for index, (x, y) in enumerate([(1.5, 2.0), (3.5, 2.0)]):
        box(f"hospital lamp {index}", hospital_light, hospital, (x - 0.6, y - 0.3, ROOM_HEIGHT - 0.04), (x + 0.6, y + 0.3, ROOM_HEIGHT - 0.005))
    box("break room lamp", break_light, break_room, (6.4, 1.7, ROOM_HEIGHT - 0.04), (7.6, 2.3, ROOM_HEIGHT - 0.005))

    # Hospital room: a bed with a patient, and an X-ray machine.
    bed_x, bed_y = 2.6, 2.6
    for index, (dx, dy) in enumerate([(-0.95, -0.4), (0.95, -0.4), (-0.95, 0.4), (0.95, 0.4)]):
        box(f"bed leg {index}", steel, hospital, (bed_x + dx - 0.03, bed_y + dy - 0.03, 0.0), (bed_x + dx + 0.03, bed_y + dy + 0.03, 0.5))
    # The frame is rails around a plastic board, so X-rays reach the detector under it.
    rail = 0.05
    box("bed rail south", steel, hospital, (bed_x - 1.0, bed_y - 0.45, 0.5), (bed_x + 1.0, bed_y - 0.45 + rail, 0.56))
    box("bed rail north", steel, hospital, (bed_x - 1.0, bed_y + 0.45 - rail, 0.5), (bed_x + 1.0, bed_y + 0.45, 0.56))
    box("bed rail west", steel, hospital, (bed_x - 1.0, bed_y - 0.45 + rail, 0.5), (bed_x - 1.0 + rail, bed_y + 0.45 - rail, 0.56))
    box("bed rail east", steel, hospital, (bed_x + 1.0 - rail, bed_y - 0.45 + rail, 0.5), (bed_x + 1.0, bed_y + 0.45 - rail, 0.56))
    box("bed board", plastic, hospital, (bed_x - 1.0 + rail, bed_y - 0.45 + rail, 0.545), (bed_x + 1.0 - rail, bed_y + 0.45 - rail, 0.56))
    box("mattress", cotton, hospital, (bed_x - 0.98, bed_y - 0.43, 0.56), (bed_x + 0.98, bed_y + 0.43, 0.72))
    box("pillow", cotton, hospital, (bed_x - 0.95, bed_y - 0.25, 0.72), (bed_x - 0.65, bed_y + 0.25, 0.8))
    # The patient lies along x, head west. Skin outside; muscle and bone inside it.
    top = 0.72
    patient = [
        ("torso", (bed_x - 0.25, bed_y, top + 0.11), (0.33, 0.17, 0.1)),
        ("head", (bed_x - 0.75, bed_y, top + 0.17), (0.11, 0.09, 0.1)),
    ]
    for name, center, radii in patient:
        sphere(f"patient {name} skin", skin, hospital, center, 1.0, radii)
        sphere(f"patient {name} muscle", muscle, hospital, center, 0.9, radii)
    sphere("patient skull", bone, hospital, (bed_x - 0.75, bed_y, top + 0.17), 0.8, (0.11, 0.09, 0.1))
    for side in (-1.0, 1.0):
        y = bed_y + side * 0.09
        leg = (bed_x + 0.45, y, top + 0.07)
        cylinder(f"patient leg skin {side:+.0f}", skin, hospital, leg, 0.065, 0.8, axis="X")
        cylinder(f"patient leg muscle {side:+.0f}", muscle, hospital, leg, 0.055, 0.78, axis="X")
        cylinder(f"patient femur {side:+.0f}", bone, hospital, leg, 0.015, 0.76, axis="X")
    cylinder("patient spine", bone, hospital, (bed_x - 0.25, bed_y, top + 0.08), 0.02, 0.6, axis="X")
    # X-ray machine: a floor stand by the lead-lined wall, an arm over the bed, a tube head
    # (steel housing lined with lead) and a detector under the mattress.
    stand_x, stand_y = 4.4, 3.3
    box("x-ray base", steel, hospital, (stand_x - 0.3, stand_y - 0.3, 0.0), (stand_x + 0.3, stand_y + 0.3, 0.1))
    cylinder("x-ray column", steel, hospital, (stand_x, stand_y, 1.1), 0.08, 2.0)
    box("x-ray arm", aluminum, hospital, (bed_x - 0.3, stand_y - 0.06, 1.85), (stand_x + 0.05, stand_y + 0.06, 1.95))
    box("x-ray arm drop", aluminum, hospital, (bed_x - 0.3, bed_y - 0.05, 1.6), (bed_x - 0.2, stand_y + 0.06, 1.7))
    box("x-ray tube housing", steel, hospital, (bed_x - 0.45, bed_y - 0.15, 1.35), (bed_x - 0.05, bed_y + 0.15, 1.6))
    box("x-ray tube shielding", lead, hospital, (bed_x - 0.43, bed_y - 0.13, 1.37), (bed_x - 0.07, bed_y + 0.13, 1.58))
    box("x-ray anode", copper, hospital, (bed_x - 0.3, bed_y - 0.03, 1.4), (bed_x - 0.2, bed_y + 0.03, 1.46))
    box("x-ray window", xray_window, hospital, (bed_x - 0.43, bed_y - 0.13, 1.344), (bed_x - 0.07, bed_y + 0.13, 1.349))
    box("x-ray detector", aluminum, hospital, (bed_x - 0.5, bed_y - 0.25, 0.5), (bed_x + 0.1, bed_y + 0.25, 0.51))

    # Break room: a counter with a broken microwave and a glass of water, and a table.
    box("counter cabinet", wood, break_room, (5.3, 3.3, 0.0), (8.8, DEPTH, 0.88))
    box("counter top", plastic, break_room, (5.3, 3.25, 0.88), (8.8, DEPTH, 0.92))
    # The microwave: a steel box (2 mm walls) with the cooking cavity on the left and the
    # electronics behind the controls on the right. The magnetron's antenna sticks into the
    # cavity. The door is a glass window over a perforated screen, whose top right corner is
    # broken off: 8 cm across, wider than half of 12 cm, so microwaves leak out.
    x0, y0, z0 = 6.0, 3.45, 0.92
    x1, y1, z1 = 6.5, 3.85, 1.22
    w = 0.002
    front = y0 + 0.02  # The door is in front of the box.
    divider = x1 - 0.12
    box("microwave bottom", painted_steel, break_room, (x0, front, z0), (x1, y1, z0 + w))
    box("microwave top", painted_steel, break_room, (x0, front, z1 - w), (x1, y1, z1))
    box("microwave back", painted_steel, break_room, (x0, y1 - w, z0 + w), (x1, y1, z1 - w))
    box("microwave left", painted_steel, break_room, (x0, front, z0 + w), (x0 + w, y1 - w, z1 - w))
    box("microwave right", painted_steel, break_room, (x1 - w, front, z0 + w), (x1, y1 - w, z1 - w))
    box("microwave divider", painted_steel, break_room, (divider - w, front, z0 + w), (divider, y1 - w, z1 - w))
    box("magnetron antenna", magnetron, break_room, (divider - w - 0.02, 3.62, 1.14), (divider - w, 3.66, 1.18))
    edge = 0.03
    win_x0, win_x1, win_z0, win_z1 = x0 + edge, divider - edge, z0 + edge, z1 - edge
    box("microwave door left", painted_steel, break_room, (x0, y0, z0), (win_x0, front, z1))
    box("microwave door right", painted_steel, break_room, (win_x1, y0, z0), (divider, front, z1))
    box("microwave door bottom", painted_steel, break_room, (win_x0, y0, z0), (win_x1, front, win_z0))
    box("microwave door top", painted_steel, break_room, (win_x0, y0, win_z1), (win_x1, front, z1))
    box("microwave door window", glass, break_room, (win_x0, y0, win_z0), (win_x1, y0 + 0.006, win_z1))
    hole = 0.08
    box("microwave door screen", door_screen, break_room, (win_x0, front - 0.004, win_z0), (win_x1 - hole, front, win_z1))
    box("microwave door screen corner", door_screen, break_room, (win_x1 - hole, front - 0.004, win_z0), (win_x1, front, win_z1 - hole))
    box("microwave controls", plastic, break_room, (divider, y0, z0), (x1, front, z1))
    mug("glass", glass, hot_water, break_room, (6.8, 3.6, 0.92))
    box("table top", wood, break_room, (6.3, 1.0, 0.72), (7.5, 1.8, 0.76))
    for index, (x, y) in enumerate([(6.35, 1.05), (7.45, 1.05), (6.35, 1.75), (7.45, 1.75)]):
        box(f"table leg {index}", steel, break_room, (x - 0.02, y - 0.02, 0.0), (x + 0.02, y + 0.02, 0.72))

    # Outside: a paved ground and an FM tower 150 m south.
    box("ground", sunlit_concrete, outside, (-300.0, -300.0, -0.5), (300.0, 300.0, -0.3))
    tower_x, tower_y, tower_height, base_half = 30.0, -150.0, 60.0, 3.0
    corners = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    levels = 8
    for level in range(levels):
        z0 = tower_height * level / levels
        z1 = tower_height * (level + 1) / levels
        h0 = base_half * (1.0 - 0.8 * level / levels)
        h1 = base_half * (1.0 - 0.8 * (level + 1) / levels)
        for index, (cx, cy) in enumerate(corners):
            nx, ny = corners[(index + 1) % 4]
            strut(f"tower leg {level} {index}", steel, outside, (tower_x + cx * h0, tower_y + cy * h0, z0), (tower_x + cx * h1, tower_y + cy * h1, z1), 0.08)
            strut(f"tower brace {level} {index}", steel, outside, (tower_x + cx * h0, tower_y + cy * h0, z0), (tower_x + nx * h1, tower_y + ny * h1, z1), 0.04)
    strut("tower mast", steel, outside, (tower_x, tower_y, tower_height), (tower_x, tower_y, tower_height + 3.0), 0.1)
    box("fm antenna", fm_antenna, outside, (tower_x - 0.15, tower_y - 0.15, tower_height + 3.0), (tower_x + 0.15, tower_y + 0.15, tower_height + 8.0))

    # The sun: low in the south-east, so it shines through the window onto the floor.
    sun_data = bpy.data.lights.new("Sun", type="SUN")
    sun = bpy.data.objects.new("Sun", sun_data)
    bpy.context.scene.collection.objects.link(sun)
    direction_to_sun = Vector((0.35, -0.8, 0.5)).normalized()
    sun.rotation_mode = "QUATERNION"
    sun.rotation_quaternion = Vector((0.0, 0.0, 1.0)).rotation_difference(direction_to_sun)

    # Views: the break room toward the window, and the hospital room.
    def camera(name, eye, target, fov_degrees, exposure_ev100):
        data = bpy.data.cameras.new(name)
        data["ems_exposure_ev100"] = exposure_ev100  # Exported as the glTF camera's extras.
        data.sensor_fit = "VERTICAL"  # Before the angle, so the angle is vertical.
        data.angle = math.radians(fov_degrees)
        obj = bpy.data.objects.new(name, data)
        bpy.context.scene.collection.objects.link(obj)
        obj.location = eye
        obj.rotation_mode = "QUATERNION"
        obj.rotation_quaternion = (Vector(target) - Vector(eye)).to_track_quat("-Z", "Y")
        return obj

    # Exposures: the sunlit break room is far brighter than the lamp-lit hospital room, and
    # outside is brighter still (EV 15 suits a sunny day).
    camera("Break room", (8.6, 3.6, 1.6), (6.6, 0.0, 1.2), 60.0, 11.5)
    camera("Hospital room", (0.4, 0.4, 1.8), (3.0, 3.0, 0.8), 60.0, 9.5)
    camera("Window view", (7.2, 1.5, 1.5), (30.0, -150.0, 25.0), 40.0, 14.5)
    camera("Counter", (6.9, 1.6, 1.5), (6.7, 3.6, 0.95), 50.0, 11.0)
    # For the other bands: looking up from the detector through the patient at the X-ray
    # tube (a radiograph); at the tube from the break room, through the partition; and at the
    # microwave's door.
    camera("Detector view", (bed_x - 0.25, bed_y, 0.52), (bed_x - 0.2, bed_y, 1.35), 40.0, 6.0)
    camera("Through the wall", (7.0, 0.3, 0.4), (bed_x - 0.25, bed_y, 1.3), 30.0, 10.0)
    camera("Microwave", (6.3, 2.7, 1.15), (6.22, y0, 1.07), 45.0, 10.5)


def export():
    GLB_PATH.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.gltf(
        filepath=str(GLB_PATH),
        export_format="GLB",
        export_extras=True,
        export_cameras=True,
        export_lights=True,
        export_apply=True,
        export_yup=True,
        export_normals=False,
        export_texcoords=False,
        export_materials="EXPORT",
    )
    print(f"Wrote {GLB_PATH.relative_to(ROOT)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--export-only", action="store_true", help="Export the existing .blend instead of rebuilding it")
    arguments = parser.parse_args()
    if arguments.export_only:
        bpy.ops.wm.open_mainfile(filepath=str(BLEND_PATH))
    else:
        build()
        BLEND_PATH.parent.mkdir(parents=True, exist_ok=True)
        bpy.ops.wm.save_as_mainfile(filepath=str(BLEND_PATH))
        print(f"Wrote {BLEND_PATH.relative_to(ROOT)}")
    export()


if __name__ == "__main__":
    main()
