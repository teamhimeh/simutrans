// Destructive geometry test for a disposable Transport Lab only. The strip
// between the main line and monorail is vacant on the starting map.
if(world.get_size().x!=160 || world.get_size().y!=120 || !tile_x(80,14,0).has_way(2))
    throw "Expected the Transport Lab test map";
local kinds=["Garden","Brick","Concrete","Express","Local","Coast"];
debug.pause();
gui.close_all_windows();
foreach(i,kind in kinds) {
    local name="S3D_Road"+kind, y=17+i;
    local desc=way_desc_x(name);
    if(desc==null) throw "No descriptor for "+name;
    local err=command_x.build_way(player_x(0),coord3d(68,y,0),coord3d(82,y,0),desc,true);
    if(err!=null && err!="" && err!=true) throw name+": "+err;
    for(local x=68;x<=82;x++) {
        local segment=tile_x(x,y,0).get_way(1);
        if(segment==null || segment.get_desc().get_name()!=name)
            throw "Wrong pavement at "+x+","+y;
    }
}
gui.visual3d("photo",true);
gui.camera3d(74,5.25,20,0,-58);
return "PASS: 6 new road types, 90 segments";
