// Before running, use the native toolbar and 3D clicks to build maglev
// (108,56)..(114,56) and narrow gauge (108,58)..(114,58) in transport-lab.
// This asserts real way objects and tests four signal placements.
try {
 function require(v,m){if(!v)throw m;}
 function checked(e){if(e!=null && e!="" && e!=true)throw e;}
 local pl=player_x(0);
 foreach(pair in [[6,56,"Maglev"],[8,58,"Narrow"]]) {
  for(local x=108;x<=114;x++)require(tile_x(x,pair[1],0).has_way(pair[0]),"UI missing way "+pair[0]);
  foreach(i,suffix in ["Signal","ChooseSignal"]) {
   local p=coord3d(110+i*2,pair[1],0),name="S3D_"+pair[2]+suffix;
   checked(command_x.build_sign_at(pl,p,sign_desc_x(name)));
   local found=false;foreach(o in tile_x(p.x,p.y,p.z).get_objects())if(o.get_type()==mo_signal)found=true;
   require(found,"Missing signal "+name);
  }
 }
 return "PASS: UI built 7 maglev and 7 narrow-gauge tiles; 4 block/choose signals built as native signal objects.";
}catch(e){return "FAIL: "+e;}
