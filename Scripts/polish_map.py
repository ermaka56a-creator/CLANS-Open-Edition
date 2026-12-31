import unreal as u
assert "CLANS-Open-Edition" in u.Paths.convert_relative_path_to_full(u.Paths.project_dir())
levels=u.get_editor_subsystem(u.LevelEditorSubsystem)
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
assert levels.load_level("/Game/CLANS/Maps/L_OpenEdition")
lib=u.EditorAssetLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
mel=u.MaterialEditingLibrary
root="/Game/CLANS/OpenMaterials"
lib.make_directory(root)
def material(name,color):
    path=root+"/"+name
    m=lib.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(name,root,u.Material,u.MaterialFactoryNew())
    assert m
    if not lib.does_asset_exist(path) or not m.get_editor_property("use_material_attributes"):
        # Newly constructed constant material. No external textures.
        mel.delete_all_material_expressions(m)
        c=mel.create_material_expression(m,u.MaterialExpressionConstant3Vector,-360,-100)
        c.set_editor_property("constant",u.LinearColor(*color,1.0))
        mel.connect_material_property(c,"",u.MaterialProperty.MP_BASE_COLOR)
        r=mel.create_material_expression(m,u.MaterialExpressionConstant,-360,80)
        r.set_editor_property("r",0.85)
        mel.connect_material_property(r,"",u.MaterialProperty.MP_ROUGHNESS)
        mel.recompile_material(m)
        assert lib.save_loaded_asset(m,False)
    return m
palette={
 "floor":material("M_OpenFloor",(0.085,0.105,0.13)),
 "wall":material("M_OpenWall",(0.16,0.22,0.28)),
 "step":material("M_OpenSteps",(0.025,0.17,0.24)),
 "door":material("M_OpenDoor",(0.28,0.13,0.045)),
}
for a in actors.get_all_level_actors():
    if isinstance(a,u.DirectionalLight):
        a.set_actor_rotation(u.Rotator(pitch=-48,yaw=24,roll=0),False)
        c=a.get_component_by_class(u.DirectionalLightComponent)
        c.set_editor_property("mobility",u.ComponentMobility.MOVABLE)
        c.set_editor_property("intensity",2.0)
    elif isinstance(a,u.PointLight):
        c=a.get_component_by_class(u.PointLightComponent)
        c.set_editor_property("intensity",900.0)
    elif isinstance(a,u.SkyLight):
        c=a.get_component_by_class(u.SkyLightComponent)
        c.set_editor_property("intensity",0.5)
    elif isinstance(a,u.StaticMeshActor):
        name=a.get_actor_label()
        key="floor" if name=="Ground" else "step" if "Step" in name or "Stairs" in name or "Landing" in name else "door" if "Door" in name else "wall"
        a.static_mesh_component.set_material(0,palette[key])
assert levels.save_current_level()
u.log("OPEN_EDITION_PALETTE_SAVED")
