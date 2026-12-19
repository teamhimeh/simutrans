// Run with tools/mcp_client.py --player-nr 1 --script (public construction).
// Load the empty assets/scenarios/transport-lab/base.sve in a disposable profile.
function checked(e,context) {if(e!=null && e!="" && e!=true)throw context+": "+e;}
function pos(x,y) {local t=square_x(x,y).get_ground_tile();return coord3d(x,y,t.z);}
function slope_at(x,y,s) {checked(command_x.set_slope(player_x(1),pos(x,y),s),"Slope "+x+","+y);}
function way(a,b) {checked(command_x.build_way(player_x(0),a,b,way_desc_x("wooden_sleeper_track"),true),"Rail");}
debug.pause();gui.close_all_windows();
if(world.get_size().x!=160 || world.get_convoy_list().get_count()!=0)throw "Use an empty Transport Lab base";
// A railway embankment with a plateau and a tapering wall at each ramp.
for(local y=24;y<=26;y++) {
    slope_at(24,y,slope.west);
    for(local x=25;x<=30;x++)slope_at(x,y,slope.all_up_slope);
    slope_at(31,y,slope.east);
}
way(pos(21,25),pos(34,25));
// Four orientations and four single-corner slopes.
foreach(i,s in [slope.west,slope.north,slope.east,slope.south,
               slope.northwest,slope.northeast,slope.southeast,slope.southwest])
    slope_at(42+i*4,24,s);
// Neighbouring edge profiles cross halfway: two complementary triangular walls.
slope_at(44,34,slope.west);slope_at(44,35,slope.east);
// Raised terrace, then a second tier. Shared equal-height faces must stay internal.
for(local x=22;x<=28;x++)for(local y=38;y<=42;y++)slope_at(x,y,slope.all_up_slope);
for(local x=24;x<=26;x++)for(local y=39;y<=41;y++)slope_at(x,y,slope.all_up_slope);
// A lowered tile needs inward-facing walls from its higher neighbours.
slope_at(36,40,slope.all_down_slope);
// A building foundation on a slope still needs its exposed walls.
checked(command_x.build_way(player_x(1),pos(50,34),pos(54,34),way_desc_x("asphalt_road"),true),"Foundation access road");
checked(command_x(tool_build_station).work(player_x(1),pos(52,34),"BusStop"),"Foundation access stop");
slope_at(52,35,slope.west);
checked(command_x(tool_build_station).work(player_x(1),pos(52,35),"Eingang"),"Foundation");
gui.visual3d("photo",true);gui.camera3d(33,4.7,32,-132,-25);
return "Retaining wall fixtures built";
