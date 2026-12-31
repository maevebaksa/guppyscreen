#include "ks_page.h"
#include "panel_icons.h"
#include "homing_panel.h"
#include "state.h"
#include "spdlog/spdlog.h"
#include "config.h"

static const float distances[] = {0.1, 0.5, 1, 5, 10, 25, 50};

LV_IMG_DECLARE(arrow_left);
LV_IMG_DECLARE(arrow_up);
LV_IMG_DECLARE(arrow_right);
LV_IMG_DECLARE(arrow_down);
LV_IMG_DECLARE(home);
LV_IMG_DECLARE(back);
LV_IMG_DECLARE(z_closer);
LV_IMG_DECLARE(z_farther);
LV_IMG_DECLARE(emergency);
LV_IMG_DECLARE(motor_off_img);

HomingPanel::HomingPanel(KWebSocketClient &websocket_client, std::mutex &lock)
  : NotifyConsumer(lock)
  , ws(websocket_client)
  , homing_cont(lv_obj_create(lv_scr_act()))
  , home_all_btn(homing_cont, &home, "Home", &HomingPanel::_handle_callback, this)
  , home_xy_btn(homing_cont, &home, "Home XY", &HomingPanel::_handle_callback, this)
  , y_up_btn(homing_cont, &arrow_up, "Y+", &HomingPanel::_handle_callback, this)
  , y_down_btn(homing_cont, &arrow_down, "Y-", &HomingPanel::_handle_callback, this)    
  , x_up_btn(homing_cont, &arrow_right, "X+", &HomingPanel::_handle_callback, this)
  , x_down_btn(homing_cont, &arrow_left, "X-", &HomingPanel::_handle_callback, this)
  , z_up_btn(homing_cont, &z_closer, "Z+", &HomingPanel::_handle_callback, this)
  , z_down_btn(homing_cont, &z_farther, "Z-", &HomingPanel::_handle_callback, this)
  , emergency_btn(homing_cont, &emergency, "Stop", &HomingPanel::_handle_callback, this,
		  "Do you want to emergency stop?",
		  [&websocket_client]() {
		    spdlog::debug("emergency stop pressed");
		    websocket_client.send_jsonrpc("printer.emergency_stop");
		  })
  , motoroff_btn(homing_cont, &motor_off_img, "Disable Motors", &HomingPanel::_handle_callback, this)
  , back_btn(homing_cont, &back, "Back", &HomingPanel::_handle_callback, this)
  , distance_selector(homing_cont, "Move Distance (mm)",
		     {"0.1", "0.5", "1", "5", "10", "25", "50", ""}, 2, 96, 12, &HomingPanel::_handle_selector_cb, this)
{
  lv_obj_clear_flag(homing_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_height(homing_cont, lv_pct(100));
  lv_obj_set_width(homing_cont, lv_pct(100));

  static lv_coord_t rows[] = {LV_GRID_FR(3),LV_GRID_FR(3),LV_GRID_FR(1),LV_GRID_FR(2),LV_GRID_TEMPLATE_LAST};
  static lv_coord_t cols[] = {LV_GRID_FR(1),LV_GRID_FR(1),LV_GRID_FR(1),LV_GRID_FR(1),LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(homing_cont,cols,rows);
  lv_obj_set_style_pad_all(homing_cont,4,0);
  lv_obj_set_style_pad_gap(homing_cont,5,0);
  auto key=[](ButtonContainer &b,int x,int y,uint32_t color){
    lv_obj_set_style_border_color(b.get_container(),lv_color_hex(color),0);
    lv_obj_set_grid_cell(b.get_container(),LV_GRID_ALIGN_STRETCH,x,1,LV_GRID_ALIGN_STRETCH,y,1);
  };
  key(home_all_btn,0,0,0xa7e100);
  key(y_up_btn,1,0,0xb10080);
  key(motoroff_btn,2,0,0xa7e100);
  key(z_up_btn,3,0,0x009384);
  key(x_down_btn,0,1,0xed6500);
  key(y_down_btn,1,1,0xb10080);
  key(x_up_btn,2,1,0xed6500);
  key(z_down_btn,3,1,0x009384);
  // Keep XY-only homing in the auxiliary position. Stop is in the rail.
  key(home_xy_btn,3,2,0xb10080);
  lv_obj_add_flag(home_xy_btn.get_button(),LV_OBJ_FLAG_HIDDEN);
  emergency_btn.hide();
  back_btn.hide();
  for(int i=0;i<3;++i) {
    position[i]=lv_label_create(homing_cont);
    lv_obj_set_grid_cell(position[i],LV_GRID_ALIGN_CENTER,i,1,LV_GRID_ALIGN_CENTER,2,1);
  }
  lv_obj_set_grid_cell(distance_selector.get_container(),LV_GRID_ALIGN_CENTER,0,4,LV_GRID_ALIGN_CENTER,3,1);
  ws.register_notify_update(this);
}

HomingPanel::~HomingPanel() {
}

void HomingPanel::update_position(const json &pos) {
  for(int i=0;i<3;++i) {
    auto value=pos.is_array() && pos.size()>size_t(i) && pos[i].is_number()
      ? fmt::format("{:.2f}",pos[i].get<double>()) : std::string("--");
    lv_label_set_text(position[i],fmt::format("{}: {}","XYZ"[i],value).c_str());
  }
}

void HomingPanel::consume(json &j) {
  auto pos=j["/params/0/gcode_move/gcode_position"_json_pointer];
  if(pos.is_array()) {
    std::lock_guard<std::mutex> lock(lv_lock);
    update_position(pos);
  }
  auto v = j["/params/0/toolhead/homed_axes"_json_pointer];
  if (!v.is_null()) {
    std::string homed_axes = v.template get<std::string>();
    std::lock_guard<std::mutex> lock(lv_lock);
    if (homed_axes.find("x") != std::string::npos) {
      x_up_btn.enable();
      x_down_btn.enable();
    } else {
      x_up_btn.disable();
      x_down_btn.disable();
    }

    if (homed_axes.find("y") != std::string::npos) {
      y_up_btn.enable();
      y_down_btn.enable();
    } else {
      y_up_btn.disable();
      y_down_btn.disable();
    }

    if (homed_axes.find("z") != std::string::npos) {
      z_up_btn.enable();
      z_down_btn.enable();
    } else {
      z_up_btn.disable();
      z_down_btn.disable();
    }
  }
}

lv_obj_t *HomingPanel::get_container() {
  return homing_cont;
}

void HomingPanel::foreground() {
  update_position(State::get_instance()->get_data("/printer_state/gcode_move/gcode_position"_json_pointer));
  auto v = State::get_instance()
    ->get_data("/printer_state/toolhead/homed_axes"_json_pointer);
  if (!v.is_null()) {
    std::string homed_axes = v.template get<std::string>();
    if (homed_axes.find("x") != std::string::npos) {
      x_up_btn.enable();
      x_down_btn.enable();
    } else {
      x_up_btn.disable();
      x_down_btn.disable();
    }

    if (homed_axes.find("y") != std::string::npos) {
      y_up_btn.enable();
      y_down_btn.enable();
    } else {
      y_up_btn.disable();
      y_down_btn.disable();
    }

    //Set the Z axis buttons
    z_up_btn.set_image(&panel_icons::z_farther);
    z_down_btn.set_image(&panel_icons::z_closer);

    if (homed_axes.find("z") != std::string::npos) {
      z_up_btn.enable();
      z_down_btn.enable();
    } else {
      z_up_btn.disable();
      z_down_btn.disable();
    }
  }

  //Set the Z axis buttons

  v = Config::get_instance()->get_json("/invert_z_icon");
  bool inverted = !v.is_null() && v.template get<bool>();
  if (inverted) {
    // UP arrow
    z_up_btn.set_image(&panel_icons::z_farther);
    z_down_btn.set_image(&panel_icons::z_closer);
  } else {
    // DOWN arrow
    z_up_btn.set_image(&panel_icons::z_closer);
    z_down_btn.set_image(&panel_icons::z_farther);
  }

  kspage::open(homing_cont, back_btn.get_container(), "Move");
}

void HomingPanel::handle_callback(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);  
  const char * distance = lv_btnmatrix_get_btn_text(distance_selector.get_selector(),
						    distance_selector.get_selected_idx());
  std::string move_op;

  if (btn == home_all_btn.get_container()) {
    spdlog::debug("home all pressed");
    ws.gcode_script("G28 X Y Z");

  }
  else if (btn == home_xy_btn.get_container()) {
    spdlog::debug("home xy pressed");
    ws.gcode_script("G28 X Y");

  }
  else if (btn == y_up_btn.get_container()) {
    spdlog::debug("y up pressed");
    move_op = fmt::format("G0 Y+{} F1200", distance);

  }
  else if (btn == y_down_btn.get_container()) {
    spdlog::debug("y down pressed");
    move_op = fmt::format("G0 Y-{} F1200", distance);

  }
  else if (btn == x_up_btn.get_container()) {
    spdlog::debug("x up pressed");
    move_op = fmt::format("G0 X+{} F1200", distance);

  }
  else if (btn == x_down_btn.get_container()) {
    spdlog::debug("x down pressed");
    move_op = fmt::format("G0 X-{} F1200", distance);

  }
  else if (btn == z_up_btn.get_container()) {
    spdlog::debug("z up pressed");
    move_op = fmt::format("G0 Z+{} F1200", distance);

  }
  else if (btn == z_down_btn.get_container()) {
    spdlog::debug("z down pressed");
    move_op = fmt::format("G0 Z-{} F1200", distance);

  }
  else if (btn == emergency_btn.get_container()) {
    spdlog::debug("emergency stop pressed");
    ws.send_jsonrpc("printer.emergency_stop");

  }
  else if (btn == motoroff_btn.get_container()) {
    spdlog::debug("motor off pressed");
    ws.gcode_script("M84");

  } else if (btn == back_btn.get_container()) {
    kspage::close(homing_cont);
  }
  else {
    spdlog::debug("Unknown action button pressed");
  }

  if (move_op.size() > 0) {
    // ws.gcode_script("G91");
    ws.gcode_script(fmt::format("G91\n{}", move_op));
  }
}

void HomingPanel::handle_selector_cb(lv_event_t *event) {
  lv_obj_t * obj = lv_event_get_target(event);
  uint32_t idx = lv_btnmatrix_get_selected_btn(obj);
  distance_selector.set_selected_idx(idx);
  spdlog::debug("selector move distance index {}", idx);
}
