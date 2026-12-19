// Run after both directions have had time to deliver passengers. Read the
// simulation's monthly history, not instantaneous speed at a station.
try {
    function total(history) {local n=0; foreach(value in history)n+=value; return n;}
    local fleet=0, passengers=0, revenue=0, ramps=0;
    foreach (c in world.get_convoy_list()) {
        local carried=total(c.get_transported_goods()), earned=total(c.get_revenue());
        if (c.is_in_depot() || c.get_state()==5 || carried<=0 || earned<=0)
            throw "No completed paid trip for "+c.get_name();
        fleet++;
        passengers+=carried;
        revenue+=earned;
    }
    if (fleet!=16) throw "Missing a vehicle";
    // Each ramp has just one branch off the mainline. Test the first tile
    // beyond it, where traffic can only be taking the corresponding ramp.
    foreach (sx in [-1,1]) foreach (sy in [-1,1]) {
        local x=sx<0 ? 79 : 80, y=sy<0 ? 49 : 50;
        foreach (radius in [5,11]) {
            local w=tile_x(x+sx*radius,y+sy,0).get_way(wt_road);
            if (!w || total(w.get_convoys_passed())==0) throw "No traffic on ramp "+sx+","+sy+" "+radius;
            ramps++;
        }
    }
    return "PASS: "+fleet+" vehicles with paid trips, "+ramps+" ramps used, "+passengers+" passenger boardings, "+revenue+" revenue";
} catch(e) {return "WAIT: "+e;}
