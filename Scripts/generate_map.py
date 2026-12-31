"""Build a small neutral original test level from engine primitives.
Run only in CLANS Open Edition. Does not read original game or licensed packs.
"""
import unreal as u
assert "CLANS-Open-Edition" in u.Paths.convert_relative_path_to_full(u.Paths.project_dir()), "Wrong project"
path="/Game/CLANS/Maps/L_OpenEdition"
lib=u.EditorAssetLibrary
if lib.does_asset_exist(path):
    raise RuntimeError("Review map exists; refusing to overwrite")
world=u.EditorLoadingAndSavingUtils.new_blank_map(False)
world.get_world_settings().set_editor_property("default_game_mode",u.load_class(None,"/Script/ClansGAME.ClansGameMode"))
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
cube=u.load_asset("/Engine/BasicShapes/Cube")
assert cube
def spawn(cls,label,loc,rot=None):
    a=actors.spawn_actor_from_class(cls,u.Vector(*loc),rot or u.Rotator())
    assert a,label
    a.set_actor_label(label)
    return a
def box(label,x,y,z,l,w,h):
    a=spawn(u.StaticMeshActor,label,(x,y,z+h/2))
    a.static_mesh_component.set_static_mesh(cube)
    a.static_mesh_component.set_collision_profile_name("BlockAll")
    a.set_actor_scale3d(u.Vector(l/100,w/100,h/100))
    return a
box("Ground",0,0,-30,5200,4000,30)
for side in [-1,1]:
    box("Boundary X "+str(side),side*2590,0,0,20,4000,250)
    box("Boundary Y "+str(side),0,side*1990,0,5200,20,250)
spawn(u.PlayerStart,"Open Edition start",(-1900,0,100))
for i in range(10):
    box("Stairs %02d"%i,-800+i*40,-1150,0,40,340,18*(i+1))
box("Landing",-380,-1150,0,200,340,180)
for i,h in enumerate([30,65,110]):
    box("Step obstacle %d"%h,-900+i*320,1000,0,180,240,h)
for y in [-1600,-600]:
    box("Room side %s"%y,1600,y,0,1100,30,340)
for x in [1065,2135]:
    for y in [-1395,-805]:
        box("Door jamb %s %s"%(x,y),x,y,0,30,410,340)
    box("Door lintel %s"%x,x,-1100,240,30,180,100)
box("Room ceiling",1600,-1100,340,1100,1030,25)
spawn(u.DirectionalLight,"Test sunlight",(0,0,500),u.Rotator(-45,20,0))
spawn(u.SkyLight,"Test skylight",(0,0,400))
u.EditorAssetLibrary.make_directory("/Game/CLANS/Maps")
assert u.EditorLoadingAndSavingUtils.save_map(world,path)
assert lib.does_asset_exist(path)
u.log("OPEN_EDITION_MAP_SAVED " + path)
