// Read one accessible snapshot and optionally send a real click or drag.
// The driver supplies action and index, and polls again after event dispatch.
local board = null, kind = null, buttons = {}, input = null;
function visit(c) {
    if (c.role == "vehicle-gallery" || c.role == "building-gallery") board = c;
    if (c.role == "combobox") kind = c;
    if (c.role == "textinput") input = c;
    if (c.role == "button" && "text" in c) buttons[c.text] <- c.screen_bounds;
    foreach (child in c.children) visit(child);
}
foreach (w in gui.get_windows()) if (w.title == "乗り物図鑑" || w.title == "建物図鑑") {
    foreach (c in gui.get_window_components(w.id)) visit(c);
}
if (!board) return "closed";
local buildings = board.role == "building-gallery";
if (!kind || !input || !("IDをコピー" in buttons) || !((buildings ? "次の配置" : "追跡") in buttons))
    throw "Missing gallery controls";
if (!("pak画像で比較" in buttons) && !("3Dモデルに戻す" in buttons)) throw "Missing comparison button";
local b = board.screen_bounds;
if (action == "source") gui.click(b.x+(2*index+1)*b.w/(2*board.columns), b.y+board.source_y);
else if (action == "search") {
    local r = input.screen_bounds;
    gui.click(r.x+r.w/2, r.y+r.h/2);
}
else if (action == "row") gui.click(b.x+20, b.y+board.first_row_y+index*board.row_height);
else if (action == "drag") {
    local x = b.x+2*b.w/3, y = b.y+b.h/3;
    gui.drag(x,y,x+55,y+19);
}
else if (action == "kind") {
    local k = kind.screen_bounds;
    gui.click(k.x+kind.next_x, k.y+k.h/2);
}
else if (action in buttons) {
    local r = buttons[action];
    gui.click(r.x+r.w/2, r.y+r.h/2);
}
else if (action != "") throw "Unknown gallery action " + action;
return "{\"count\":"+board.choice_count+",\"selection\":"+board.selection+
       ",\"buildings\":"+buildings+",\"partial\":"+board.partial_count+
       ",\"layout\":"+board.layout+",\"layouts\":"+board.layouts+",\"columns\":"+board.columns+
       ",\"total\":"+board.total_count+",\"models\":"+board.model_count+
       ",\"generation\":"+board.model_generation+",\"index\":"+board.catalog_index+
       ",\"filter\":\""+board.filter+"\",\"preview\":\""+board.preview_source+"\""+
       ",\"has_model\":"+board.has_model+",\"comparing\":"+board.comparing+
       ",\"restore_button\":"+("3Dモデルに戻す" in buttons)+
       ",\"live\":"+board.in_service+",\"sources\":"+board.source_count+
       ",\"yaw\":"+board.yaw+",\"pitch\":"+board.pitch+",\"kind\":"+kind.selection+
       ",\"groups\":"+kind.choice_count+",\"top\":"+board.first_row+
       ",\"editing\":"+input.focused+"}";
