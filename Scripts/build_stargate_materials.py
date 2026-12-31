"""
build_stargate_materials.py
===========================

Izgradi materijale vrata Stargatea (Docs/PLAN_Stargate.md, cetvrti korak) u /Game/Stargate. Crta ih
AStargateEffectActor; putevi su u UMinecraftCloneSettings (Project Settings > Game > MinecraftClone > Stargate).

Pokretanje iz editora:   Tools > MinecraftClone > Build Stargate Materials

Pokretanje headless:     UnrealEditor-Cmd.exe MinecraftClone.uproject
                         -run=pythonscript -script="Scripts/build_stargate_materials.py"

    M_StargateHorizon   horizont dogadaja: proziran, bez osvjetljenja, dvostran. Plava boja koja se mreska u
                        krugovima od sredine i u kosim valovima; sredina je svjetlija, rub otvora tamniji.
    M_StargateKawoosh   nestabilni vrtlog: proziran plavo-bijeli, treperi po visini; prozirnost "Opacity"
                        mijenja actor dok se vrtlog vraca.
    M_StargateChevron   sjaj zakljucanog chevrona: aditivna narancasta preko bloka oboda.

Postojeci materijal se gradi iznova (graf se cisti), pa parametri ostaju samo ono sto pise ovdje.
"""

import unreal

STARGATE_DIR = "/Game/Stargate"

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary

_failures = []


def _fail(message):
    _failures.append(message)
    unreal.log_error("[StargateMaterials] " + message)


def _info(message):
    unreal.log("[StargateMaterials] " + message)


def _expr(material, expression_class, x, y):
    return MEL.create_material_expression(material, expression_class, x, y)


def _connect(src, src_output, dst, dst_input):
    if not MEL.connect_material_expressions(src, src_output, dst, dst_input):
        _fail("spoj odbijen: {0}.'{1}' -> {2}.'{3}'".format(
            src.get_class().get_name(), src_output, dst.get_class().get_name(), dst_input))


def _connect_property(src, src_output, prop, label):
    if not MEL.connect_material_property(src, src_output, prop):
        _fail("spoj na {0} odbijen".format(label))


def _scalar(material, name, value, x, y):
    node = _expr(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    return node


def _vector(material, name, rgba, x, y):
    node = _expr(material, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(*rgba))
    return node


def _custom(material, code, inputs, x, y, output_type):
    node = _expr(material, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", output_type)
    custom_inputs = []
    for name in inputs:
        custom_input = unreal.CustomInput()
        custom_input.set_editor_property("input_name", name)
        custom_inputs.append(custom_input)
    node.set_editor_property("inputs", custom_inputs)
    return node


def _clear_graph(material):
    # delete_all_material_expressions brise iz liste kroz koju iterira, pa jednim prolazom ostavi svaki drugi cvor
    for _ in range(64):
        if MEL.get_num_material_expressions(material) == 0:
            return
        MEL.delete_all_material_expressions(material)
    _fail("{0}: graf se ne da ocistiti".format(material.get_name()))


def _new_material(name, blend_mode):
    package_path = "{0}/{1}".format(STARGATE_DIR, name)
    material = EAL.load_asset(package_path) if EAL.does_asset_exist(package_path) else None
    if material is None:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, STARGATE_DIR, unreal.Material, unreal.MaterialFactoryNew())
        if material is None:
            _fail("ne mogu kreirati {0}".format(package_path))
            return None
        _info("kreiran {0}".format(package_path))
    else:
        _clear_graph(material)
        _info("postojeci {0} - graf se gradi iznova".format(package_path))
    material.set_editor_property("blend_mode", blend_mode)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    return material


def _compile_and_save(material):
    # Headless commandlet shadere ne prevodi - greska prevodenja vidi se tek u editoru
    MEL.recompile_material(material)
    EAL.save_loaded_asset(material, only_if_is_dirty=False)
    return material


# UV ravnine je 0..1 preko otvora; P je tocka od -1 do 1 sa sredistem u sredini otvora
HORIZON_CODE = """
float2 P = UV * 2.0 - 1.0;
float R = length(P);
float Rings = sin(R * RippleScale - T * RippleSpeed) * 0.5 + 0.5;
float Waves = sin(dot(P, float2(0.7, 1.0)) * RippleScale * 0.6 + T * RippleSpeed * 0.7) * 0.5 + 0.5;
float Ripple = lerp(0.55, 1.0, Rings * 0.7 + Waves * 0.3);
float Center = 1.0 + 0.6 * saturate(1.0 - R);
float Edge = saturate((1.0 - max(abs(P.x), abs(P.y))) * 6.0);
return Color.rgb * Brightness * Ripple * Center * lerp(0.4, 1.0, Edge);
"""

KAWOOSH_CODE = """
float Flicker = 0.75 + 0.25 * sin(T * 23.0 + WP.z * 0.05) * sin(T * 11.0 + WP.x * 0.03 + WP.y * 0.03);
return Color.rgb * Brightness * Flicker;
"""


def build_horizon():
    material = _new_material("M_StargateHorizon", unreal.BlendMode.BLEND_TRANSLUCENT)
    if material is None:
        return None
    uv = _expr(material, unreal.MaterialExpressionTextureCoordinate, -900, -200)
    time_node = _expr(material, unreal.MaterialExpressionTime, -900, -100)
    color = _vector(material, "HorizonColor", (0.15, 0.45, 1.0, 1.0), -900, 0)
    brightness = _scalar(material, "Brightness", 2.5, -900, 150)
    ripple_scale = _scalar(material, "RippleScale", 14.0, -900, 250)
    ripple_speed = _scalar(material, "RippleSpeed", 3.0, -900, 350)
    opacity = _scalar(material, "Opacity", 0.85, -300, 300)
    code = _custom(material, HORIZON_CODE, ["UV", "T", "Color", "Brightness", "RippleScale", "RippleSpeed"], -500, 0,
                   unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    _connect(uv, "", code, "UV")
    _connect(time_node, "", code, "T")
    _connect(color, "", code, "Color")
    _connect(brightness, "", code, "Brightness")
    _connect(ripple_scale, "", code, "RippleScale")
    _connect(ripple_speed, "", code, "RippleSpeed")
    _connect_property(code, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR, "Emissive Color")
    _connect_property(opacity, "", unreal.MaterialProperty.MP_OPACITY, "Opacity")
    return _compile_and_save(material)


def build_kawoosh():
    material = _new_material("M_StargateKawoosh", unreal.BlendMode.BLEND_TRANSLUCENT)
    if material is None:
        return None
    world_position = _expr(material, unreal.MaterialExpressionWorldPosition, -900, -200)
    time_node = _expr(material, unreal.MaterialExpressionTime, -900, -100)
    color = _vector(material, "KawooshColor", (0.55, 0.8, 1.0, 1.0), -900, 0)
    brightness = _scalar(material, "Brightness", 4.0, -900, 150)
    opacity = _scalar(material, "Opacity", 0.8, -300, 300)
    code = _custom(material, KAWOOSH_CODE, ["WP", "T", "Color", "Brightness"], -500, 0,
                   unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    _connect(world_position, "", code, "WP")
    _connect(time_node, "", code, "T")
    _connect(color, "", code, "Color")
    _connect(brightness, "", code, "Brightness")
    _connect_property(code, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR, "Emissive Color")
    _connect_property(opacity, "", unreal.MaterialProperty.MP_OPACITY, "Opacity")
    return _compile_and_save(material)


def build_chevron():
    material = _new_material("M_StargateChevron", unreal.BlendMode.BLEND_ADDITIVE)
    if material is None:
        return None
    color = _vector(material, "ChevronColor", (1.0, 0.45, 0.05, 1.0), -600, 0)
    glow = _scalar(material, "Glow", 1.5, -600, 150)
    multiply = _expr(material, unreal.MaterialExpressionMultiply, -300, 50)
    _connect(color, "", multiply, "A")
    _connect(glow, "", multiply, "B")
    _connect_property(multiply, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR, "Emissive Color")
    return _compile_and_save(material)


def main():
    _failures[:] = []
    _info("=== pocetak ===")
    if not EAL.does_directory_exist(STARGATE_DIR):
        EAL.make_directory(STARGATE_DIR)
    built = [build_horizon(), build_kawoosh(), build_chevron()]
    _info("=== gotovo: {0}/3 materijala, {1} gresaka ===".format(
        sum(1 for asset in built if asset is not None), len(_failures)))
    for message in _failures:
        unreal.log_error("[StargateMaterials] NEUSPJEH: " + message)


main()
