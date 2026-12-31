import unreal as u
assert "CLANS-Open-Edition" in u.Paths.convert_relative_path_to_full(u.Paths.project_dir())
levels=u.get_editor_subsystem(u.LevelEditorSubsystem)
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
assert levels.load_level("/Game/CLANS/Maps/L_OpenEdition")
world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
for a in actors.get_all_level_actors():
    if isinstance(a,u.DirectionalLight):
        a.set_actor_rotation(u.Rotator(pitch=-48,yaw=24,roll=0),False)
        c=a.get_component_by_class(u.DirectionalLightComponent)
        c.set_editor_property("mobility",u.ComponentMobility.MOVABLE)
        c.set_editor_property("intensity",12.0)
    if isinstance(a,u.SkyLight):
        c=a.get_component_by_class(u.SkyLightComponent)
        c.set_editor_property("mobility",u.ComponentMobility.MOVABLE)
        c.set_editor_property("intensity",2.0)
for i,x in enumerate([-1800,-500,800,1900]):
    a=actors.spawn_actor_from_class(u.PointLight,u.Vector(x,0,500))
    a.set_actor_label("Open ambient %d"%i)
    c=a.get_component_by_class(u.PointLightComponent)
    c.set_editor_property("mobility",u.ComponentMobility.MOVABLE)
    c.set_editor_property("intensity",45000.0)
    c.set_editor_property("attenuation_radius",2800.0)
    c.set_editor_property("cast_shadows",False)
assert levels.save_current_level()
u.log("OPEN_EDITION_LIGHTING_SAVED")
