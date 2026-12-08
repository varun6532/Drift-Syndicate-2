# Rebuilds the DS2_Lobby set (architecture, lights, signage, flag, 8 display bays) and saves the map.
# Idempotent: clears its own Lobby/Arch, Lobby/Light, Lobby/Display folders first. Run with the editor NOT on DS2_Lobby:
#   UnrealEditor-Cmd.exe DS2.uproject -run=pythonscript -script=<abs path>/Tools/DS2Lobby/build_lobby.py -unattended -nullrhi

import math
import unreal

def log(m): unreal.log("BUILD " + str(m))

MAP = "/Game/DS2_Work/Maps/Frontend/DS2_Lobby"
MATDIR = "/Game/DS2_Work/Materials"
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()

# ------------------------------------------------------------------ materials
def ensure_master(name, kind):
    path = MATDIR + "/" + name
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    mat = AT.create_asset(name, MATDIR, unreal.Material, unreal.MaterialFactoryNew())
    if kind == "emissive":
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        col = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -500, 0)
        col.set_editor_property("parameter_name", "Color")
        col.set_editor_property("default_value", unreal.LinearColor(1, 0.45, 0.12, 1))
        inten = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -500, 200)
        inten.set_editor_property("parameter_name", "Intensity")
        inten.set_editor_property("default_value", 5.0)
        mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, 100)
        MEL.connect_material_expressions(col, "", mul, "A")
        MEL.connect_material_expressions(inten, "", mul, "B")
        MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        bc = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -500, 0)
        bc.set_editor_property("parameter_name", "BaseColor")
        bc.set_editor_property("default_value", unreal.LinearColor(0.05, 0.05, 0.05, 1))
        me = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -500, 200)
        me.set_editor_property("parameter_name", "Metallic")
        ro = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -500, 300)
        ro.set_editor_property("parameter_name", "Roughness")
        ro.set_editor_property("default_value", 0.6)
        MEL.connect_material_property(bc, "", unreal.MaterialProperty.MP_BASE_COLOR)
        MEL.connect_material_property(me, "", unreal.MaterialProperty.MP_METALLIC)
        MEL.connect_material_property(ro, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    EAL.save_asset(path)
    return mat

def ensure_mi(name, parent, vectors, scalars):
    path = MATDIR + "/" + name
    if EAL.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = AT.create_asset(name, MATDIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", parent)
    for k, v in vectors.items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    for k, v in scalars.items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    MEL.update_material_instance(mi)
    EAL.save_asset(path)
    return mi

M_EM = ensure_master("M_DS2_Emissive", "emissive")
M_SU = ensure_master("M_DS2_Surface", "surface")
MAT = {
    "graphite":  ensure_mi("MI_DS2_Graphite",      M_SU, {"BaseColor": (0.040, 0.042, 0.046, 1)}, {"Metallic": 0.0, "Roughness": 0.72}),
    "feature":   ensure_mi("MI_DS2_FeaturePanel",  M_SU, {"BaseColor": (0.070, 0.072, 0.076, 1)}, {"Metallic": 0.0, "Roughness": 0.55}),
    "darkmetal": ensure_mi("MI_DS2_DarkMetal",     M_SU, {"BaseColor": (0.050, 0.050, 0.053, 1)}, {"Metallic": 0.9, "Roughness": 0.38}),
    "plinth":    ensure_mi("MI_DS2_PlinthGloss",   M_SU, {"BaseColor": (0.018, 0.018, 0.020, 1)}, {"Metallic": 0.1, "Roughness": 0.32}),
    "aisle":     ensure_mi("MI_DS2_AislePolished", M_SU, {"BaseColor": (0.022, 0.022, 0.024, 1)}, {"Metallic": 0.0, "Roughness": 0.62}),
    "amber":     ensure_mi("MI_DS2_AmberLED",      M_EM, {"Color": (1.0, 0.36, 0.08, 1)}, {"Intensity": 6.0}),
    "ambersoft": ensure_mi("MI_DS2_AmberGlow",     M_EM, {"Color": (1.0, 0.36, 0.08, 1)}, {"Intensity": 1.0}),
    "softbox":   ensure_mi("MI_DS2_SoftboxWhite",  M_EM, {"Color": (1.0, 0.97, 0.93, 1)}, {"Intensity": 7.0}),
    "white":     ensure_mi("MI_DS2_WhiteLED",      M_EM, {"Color": (1.0, 0.97, 0.93, 1)}, {"Intensity": 14.0}),
}
MAT["floor"] = ensure_mi("MI_DS2_FloorGraphite", unreal.load_asset("/Game/Warehouse/Materials/Instances/MI_Concrete_Floor_Dark_WS"),
                       {"Base Color Multiplier": (0.34, 0.34, 0.36, 1)}, {"Dust Opacity": 0.12, "Roughness Multiplier": 0.75})
CUBE = unreal.load_asset("/Engine/BasicShapes/Cube")
CYL = unreal.load_asset("/Engine/BasicShapes/Cylinder")
WALL = unreal.load_asset("/Game/Warehouse/Assets/Structural/Exterior/SM_4x4_Exterior_wall_Vertical")

# ------------------------------------------------------------------ level
unreal.EditorLoadingAndSavingUtils.load_map(MAP)
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
actors = EAS.get_all_level_actors()

OLD_FOLDERS = ("Lobby/Structure", "Lobby/Props")
MY_FOLDERS = ("Lobby/Arch", "Lobby/Light", "Lobby/Display")
removed = 0
keep = {}
for a in actors:
    folder = str(a.get_folder_path())
    cls = a.get_class().get_name()
    lab = a.get_actor_label()
    if folder in OLD_FOLDERS or folder in MY_FOLDERS or cls in ("BP_CarSpawn_C", "DirectionalLight", "SpotLight", "RectLight", "PointLight"):
        EAS.destroy_actor(a); removed += 1
    else:
        keep[lab] = a
log("removed %d, kept %s" % (removed, sorted(keep.keys())))

def R(yaw=0.0, pitch=0.0, roll=0.0):
    return unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw)

def box(label, folder, center, size, mat, yaw=0.0, mesh=None, pitch=0.0, shadows=True, roll=0.0):
    m = mesh or CUBE
    a = EAS.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*center), R(yaw, pitch, roll))
    a.static_mesh_component.set_static_mesh(m)
    a.set_actor_label(label); a.set_folder_path(folder)
    if mesh is None or mesh == CYL:
        a.set_actor_scale3d(unreal.Vector(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
    else:
        a.set_actor_scale3d(unreal.Vector(*size))
    c = a.static_mesh_component
    if mat is not None:
        for i in range(c.get_num_materials()):
            c.set_material(i, mat)
    c.set_editor_property("cast_shadow", shadows)
    return a

def light(cls, label, loc, rot, intensity, color_temp=None, color=None, shadows=True, **props):
    a = EAS.spawn_actor_from_class(cls, unreal.Vector(*loc), rot)
    a.set_actor_label(label); a.set_folder_path("Lobby/Light")
    lc = a.get_component_by_class(unreal.LightComponent)
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
    lc.set_editor_property("intensity", intensity)
    if color_temp:
        lc.set_editor_property("use_temperature", True)
        lc.set_editor_property("temperature", color_temp)
    if color:
        lc.set_editor_property("light_color", unreal.Color(*color))
    lc.set_editor_property("cast_shadows", shadows)
    for k, v in props.items():
        lc.set_editor_property(k, v)
    return a

def fwd(yaw, d):
    r = math.radians(yaw)
    return (math.cos(r) * d, math.sin(r) * d)

A, L, D = "Lobby/Arch", "Lobby/Light", "Lobby/Display"
X0, X1, HW, CEIL = -1300.0, 3350.0, 1900.0, 1050.0   # front wall, identity wall, half width, ceiling underside
XC, LEN = (X0 + X1) / 2.0, X1 - X0

# --- shell
box("Floor", A, (XC, 0, -25), (LEN + 100, 2 * HW + 100, 50), MAT["floor"])
box("Ceiling", A, (XC, 0, CEIL + 50), (LEN + 100, 2 * HW + 100, 100), MAT["graphite"], shadows=True)
for side, s in (("L", -1), ("R", 1)):
    for i in range(12):
        for row, z in enumerate((200.0, 600.0, 1000.0)):
            box("Wall%s_%02d_%d" % (side, i, row), A, (X0 + 200 + 400 * i, s * (HW + 6), z), (1, 1, 1), None, yaw=90.0, mesh=WALL)
    box("Cove_%s" % side, A, (XC, s * (HW - 15), 12), (LEN, 30, 24), MAT["darkmetal"])
    box("CoveLED_%s" % side, A, (XC, s * (HW - 31), 22), (LEN, 2, 2), MAT["amber"], shadows=False)
    box("Girder_%s" % side, A, (XC, s * 1100, CEIL - 30), (LEN, 40, 60), MAT["darkmetal"])
BEAMS_X = (-375.0, 375.0, 1125.0, 1875.0, 2625.0)
for i, bx in enumerate(BEAMS_X):
    box("Beam_%02d" % i, A, (bx, 0, CEIL - 40), (60, 2 * HW, 80), MAT["darkmetal"])
    for s in (-1, 1):
        box("Pilaster_%02d_%s" % (i, "L" if s < 0 else "R"), A, (bx, s * (HW - 30), CEIL / 2), (70, 60, CEIL), MAT["darkmetal"])

# --- identity wall (DS2 branding)
box("IdentityWall", A, (X1 + 20, 0, CEIL / 2), (40, 2 * HW, CEIL), MAT["graphite"])
box("IdentityPanel", A, (X1 - 10, 0, 560), (20, 2400, 860), MAT["feature"])
for s in (-1, 1):
    box("IdentityLED_%s" % ("L" if s < 0 else "R"), A, (X1 - 22, s * 1340, 560), (4, 6, 860), MAT["amber"], shadows=False)

# Anton needs ~1.5x its point size in line height: a panel shorter than that crops the letters' feet.
def wordmark(label, loc, yaw, scale, title_size=240, spacing=120, draw=(3200, 460), color=(0.80, 0.80, 0.78, 1), rule=True):
    w = EAS.spawn_actor_from_class(unreal.DS2LobbySign, unreal.Vector(*loc), R(yaw))
    w.set_actor_label(label); w.set_folder_path(D)
    w.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    w.set_editor_property("title", "DRIFT SYNDICATE 2")
    w.set_editor_property("title_size", title_size)
    w.set_editor_property("title_letter_spacing", spacing)
    w.set_editor_property("title_color", unreal.LinearColor(*color))
    w.set_editor_property("show_accent_rule", rule)
    w.set_editor_property("draw_size", unreal.Vector2D(*draw))
    return w

# middle wall: wordmark across the top, the flag centred beneath it
wordmark("Sign_Identity", (X1 - 24, 0, 840), 180.0, 0.7, title_size=250, spacing=100, draw=(3300, 380),
         color=(0.95, 0.95, 0.93, 1))
light(unreal.SpotLight, "Wash_Identity_L", (X1 - 700, -700, CEIL - 120), R(0.0, -25.0), 40, 4200, shadows=False,
      outer_cone_angle=40.0, inner_cone_angle=20.0, attenuation_radius=1800.0)
light(unreal.SpotLight, "Wash_Identity_R", (X1 - 700, 700, CEIL - 120), R(0.0, -25.0), 40, 4200, shadows=False,
      outer_cone_angle=40.0, inner_cone_angle=20.0, attenuation_radius=1800.0)

# --- entry (front wall with portal and a short tunnel)
OPEN_HW, OPEN_H = 400.0, 400.0
for s in (-1, 1):
    box("FrontWall_%s" % ("L" if s < 0 else "R"), A, (X0 - 20, s * (OPEN_HW + (HW - OPEN_HW) / 2), CEIL / 2), (40, HW - OPEN_HW, CEIL), MAT["graphite"])
    box("PortalJamb_%s" % ("L" if s < 0 else "R"), A, (X0 + 5, s * (OPEN_HW + 25), OPEN_H / 2), (50, 50, OPEN_H + 40), MAT["darkmetal"])
    box("Tunnel_Wall_%s" % ("L" if s < 0 else "R"), A, (X0 - 400, s * (OPEN_HW + 20), OPEN_H / 2), (800, 40, OPEN_H), MAT["graphite"])
box("FrontWall_Lintel", A, (X0 - 20, 0, OPEN_H + (CEIL - OPEN_H) / 2), (40, 2 * OPEN_HW, CEIL - OPEN_H), MAT["graphite"])
box("PortalHeader", A, (X0 + 5, 0, OPEN_H + 20), (50, 2 * OPEN_HW + 100, 40), MAT["darkmetal"])
box("PortalLED", A, (X0 + 5, 0, OPEN_H - 2), (20, 2 * OPEN_HW - 40, 3), MAT["white"], shadows=False)
box("Tunnel_Floor", A, (X0 - 400, 0, -25), (800, 2 * OPEN_HW + 80, 50), MAT["floor"])
box("Tunnel_Ceiling", A, (X0 - 400, 0, OPEN_H + 20), (800, 2 * OPEN_HW + 80, 40), MAT["graphite"])
box("Tunnel_End", A, (X0 - 820, 0, OPEN_H / 2), (40, 2 * OPEN_HW + 80, OPEN_H), MAT["graphite"])
box("Tunnel_EndLED", A, (X0 - 798, 0, 260), (4, 300, 4), MAT["ambersoft"], shadows=False)

# --- centre aisle
box("Aisle", A, (XC - 125, 0, 0.5), (LEN - 250, 500, 2), MAT["aisle"])
for s in (-1, 1):
    box("AisleLED_%s" % ("L" if s < 0 else "R"), A, (XC - 125, s * 252, 1.2), (LEN - 250, 3, 2), MAT["ambersoft"], shadows=False)

# --- eight display bays
ROW_X = (0.0, 750.0, 1500.0, 2250.0)
ROW_Y, YAW_L = 600.0, 110.0
pads, key_lights, markers = [], [], []
for slot in range(8):
    col, left = slot // 2, (slot % 2 == 0)
    px, py = ROW_X[col], (-ROW_Y if left else ROW_Y)
    yaw = YAW_L if left else -YAW_L
    n = slot + 1
    pads.append(unreal.Transform(location=unreal.Vector(px, py, 50.0), rotation=R(yaw), scale=unreal.Vector(1, 1, 1)))
    box("Bay%02d_Lip" % n, A, (px, py, 2), (568, 568, 4), MAT["ambersoft"], mesh=CYL, shadows=False)
    box("Bay%02d_Plinth" % n, A, (px, py, 8), (560, 560, 12), MAT["plinth"], mesh=CYL)
    # overhead softbox + hangers + key light (dims while the bay is open)
    box("Bay%02d_SoftboxFrame" % n, A, (px, py, CEIL - 120), (480, 230, 16), MAT["darkmetal"], yaw=yaw)
    box("Bay%02d_Softbox" % n, A, (px, py, CEIL - 129), (460, 210, 4), MAT["softbox"], yaw=yaw, shadows=False)
    for h in (-1, 1):
        hx, hy = fwd(yaw, h * 200)
        box("Bay%02d_Hanger%d" % (n, h), A, (px + hx, py + hy, CEIL - 56), (3, 3, 112), MAT["darkmetal"], shadows=False)
    key_lights.append(light(unreal.RectLight, "Key_Bay%02d" % n, (px, py, CEIL - 140), R(yaw, -90.0), 320, 5600,
                            source_width=200.0, source_height=440.0, barn_door_angle=35.0, barn_door_length=30.0,
                            attenuation_radius=1600.0, volumetric_scattering_intensity=0.6))
    # open-bay marker lying on the plinth, readable from the aisle; hidden while a car is parked here
    m = EAS.spawn_actor_from_class(unreal.DS2LobbySign, unreal.Vector(px, py, 15.0), R(180.0, 90.0))  # reads upright from the entrance
    m.set_actor_label("Bay%02d_OpenMarker" % n); m.set_folder_path(D)
    m.set_actor_scale3d(unreal.Vector(0.45, 0.45, 0.45))
    m.set_editor_property("kicker", "BAY")
    m.set_editor_property("title", "%02d" % n)
    m.set_editor_property("subtitle", "OPEN")
    m.set_editor_property("kicker_size", 40)
    m.set_editor_property("title_size", 200)
    m.set_editor_property("subtitle_size", 40)
    m.set_editor_property("title_color", unreal.LinearColor(0.55, 0.56, 0.58, 1))
    m.set_editor_property("draw_size", unreal.Vector2D(700, 560))
    markers.append(m)

# --- track information area (back-left corner)
BX, BY, BYAW = 2950.0, -1480.0, 140.8
bfx, bfy = fwd(BYAW, -22)
box("Board_Monolith", A, (BX + bfx, BY + bfy, 250), (24, 330, 320), MAT["darkmetal"], yaw=BYAW)
box("Board_Base", A, (BX + bfx, BY + bfy, 6), (140, 380, 12), MAT["darkmetal"], yaw=BYAW)
box("Board_TopLED", A, (BX + bfx, BY + bfy, 411), (26, 330, 3), MAT["amber"], yaw=BYAW, shadows=False)
board = EAS.spawn_actor_from_class(unreal.DS2LobbyTrackBoard, unreal.Vector(BX, BY, 250), R(BYAW))
board.set_actor_label("TrackBoard"); board.set_folder_path(D)
board.set_actor_scale3d(unreal.Vector(0.24, 0.24, 0.24))

# --- "DRIFT SYNDICATE 2" lettering along both side walls (in front of the pilasters)
for s, side in ((-1, "L"), (1, "R")):
    wordmark("Sign_Wall%s" % side, (1125, s * (HW - 78), 760), -s * 90.0, 0.8, title_size=250, spacing=200,
             draw=(4200, 480), color=(0.72, 0.72, 0.70, 1), rule=False)
# front wall: above the entrance portal, facing into the club
wordmark("Sign_Front", (X0 + 2, 0, 760), 0.0, 0.7, title_size=250, spacing=140, draw=(3600, 480), color=(0.80, 0.80, 0.78, 1))

# --- Indian flag on the identity wall (left of the wordmark), framed, with its own soft wash
FLAG_TEX = "/Game/DS2_Work/Textures/T_DS2_Flag_India"
if not EAL.does_asset_exist(FLAG_TEX):
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", unreal.Paths.project_dir() + "Tools/DS2Lobby/T_DS2_Flag_India.png")
    t.set_editor_property("destination_path", "/Game/DS2_Work/Textures")
    t.set_editor_property("destination_name", "T_DS2_Flag_India")
    t.set_editor_property("automated", True); t.set_editor_property("save", True); t.set_editor_property("replace_existing", True)
    AT.import_asset_tasks([t])
flag_tex = unreal.load_asset(FLAG_TEX)
FLAG_MAT = MATDIR + "/M_DS2_Flag_India"
if not EAL.does_asset_exist(FLAG_MAT):
    fm = AT.create_asset("M_DS2_Flag_India", MATDIR, unreal.Material, unreal.MaterialFactoryNew())
    ts = MEL.create_material_expression(fm, unreal.MaterialExpressionTextureSample, -400, 0)
    ts.set_editor_property("texture", flag_tex)
    ro = MEL.create_material_expression(fm, unreal.MaterialExpressionConstant, -400, 250)
    ro.set_editor_property("r", 0.8)
    MEL.connect_material_property(ts, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(ro, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(fm); EAL.save_asset(FLAG_MAT)
flag_mat = unreal.load_asset(FLAG_MAT)
PLANE = unreal.load_asset("/Engine/BasicShapes/Plane")
FY, FZ = 0.0, 440.0
box("Flag_Frame", A, (X1 - 26, FY, FZ), (12, 630, 420), MAT["darkmetal"])
flag = box("Flag_India", D, (X1 - 33, FY, FZ), (6.0, 4.0, 1.0), flag_mat, mesh=PLANE, yaw=90.0, roll=90.0, shadows=False)
light(unreal.SpotLight, "Wash_Flag", (X1 - 600, FY, CEIL - 100), R(0.0, -48.0), 45, 5200, shadows=False,
      outer_cone_angle=26.0, inner_cone_angle=14.0, attenuation_radius=1400.0)

# --- wall grazers: reveal the ribbed side walls between the pilasters
for s, side in ((-1, "L"), (1, "R")):
    for i, gx in enumerate(ROW_X):
        light(unreal.SpotLight, "Graze_%s%d" % (side, i), (gx, s * (HW - 260), CEIL - 70), R(s * 90.0, -72.0), 22, 3600, shadows=False,
              outer_cone_angle=34.0, inner_cone_angle=12.0, attenuation_radius=1400.0)


# --- soft fill so shadows never crush to pure black
for i, fx in enumerate((300.0, 1900.0)):
    light(unreal.RectLight, "Fill_%d" % i, (fx, 0, CEIL - 60), R(0.0, -90.0), 14, 4800, shadows=False,
          source_width=1600.0, source_height=1200.0, attenuation_radius=2600.0)

# --- existing systems: pads, cameras, rigs, atmosphere
mgr = keep["DS2LobbyShowroomManager"]
mgr.set_actor_location(unreal.Vector(0, 0, 0), False, False)
mgr.set_editor_property("pad_relative_transforms", pads)
mgr.set_editor_property("pad_key_lights", key_lights)
mgr.set_editor_property("empty_pad_markers", markers)
mgr.set_editor_property("nameplate_height", 170.0)

cam = keep["CameraPoint"]
cam.set_actor_location_and_rotation(unreal.Vector(X0 + 250, 0, 380), R(0.0, -9.0), False, False)
cam.camera_component.set_editor_property("field_of_view", 62.0)
keep["ShowcaseRig_WideOrbit"].set_actor_location(unreal.Vector(1125, 0, 0), False, False)

fog = keep.get("ExponentialHeightFog")
if fog:
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fc.set_editor_property("fog_density", 0.015)
    fc.set_editor_property("fog_height_falloff", 0.4)
    fc.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.004, 0.004, 0.005, 1))
    fc.set_editor_property("enable_volumetric_fog", True)
    fc.set_editor_property("volumetric_fog_scattering_distribution", 0.5)
    fc.set_editor_property("volumetric_fog_extinction_scale", 0.6)
sky = keep.get("Ambient_SkyLight")
if sky:
    sc = sky.get_component_by_class(unreal.SkyLightComponent)
    sc.set_mobility(unreal.ComponentMobility.MOVABLE)
    sc.set_editor_property("intensity", 0.15)
    sc.set_editor_property("lower_hemisphere_is_black", True)

pp = keep.get("PostProcess_Lobby")
if pp:
    s = pp.get_editor_property("settings")
    for k, v in (("override_bloom_intensity", True), ("bloom_intensity", 0.4),
                 ("override_vignette_intensity", True), ("vignette_intensity", 0.35),
                 ("override_auto_exposure_bias", True), ("auto_exposure_bias", 0.0),
                 ("override_auto_exposure_min_brightness", True), ("auto_exposure_min_brightness", 3.0),
                 ("override_auto_exposure_max_brightness", True), ("auto_exposure_max_brightness", 3.0)):
        try: s.set_editor_property(k, v)
        except Exception as e: log("pp %s: %s" % (k, e))
    pp.set_editor_property("settings", s)

ok = unreal.EditorLoadingAndSavingUtils.save_map(unreal.EditorLevelLibrary.get_editor_world(), MAP)
log("saved=%s actors=%d" % (ok, len(EAS.get_all_level_actors())))
