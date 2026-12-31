#include "ks_icons.h"
#include "panel_icons.h"
#include "extruder_panel.h"
#include "state.h"
#include "config.h"
#include "spdlog/spdlog.h"

#include <limits>

LV_IMG_DECLARE(back);
LV_IMG_DECLARE(spoolman_img);
LV_IMG_DECLARE(extrude_img);
LV_IMG_DECLARE(retract_img);
LV_IMG_DECLARE(unload_filament_img);
LV_IMG_DECLARE(load_filament_img);
LV_IMG_DECLARE(extruder);
LV_IMG_DECLARE(cooldown_img);

ExtruderPanel::ExtruderPanel(KWebSocketClient &websocket_client,
			     std::mutex &lock,
			     Numpad &numpad,
			     SpoolmanPanel &sm)
  : NotifyConsumer(lock)
  , ws(websocket_client)
  , panel_cont(lv_obj_create(lv_scr_act()))
  , spoolman_panel(sm)
  , tool_card(lv_obj_create(panel_cont))
  , tool_label(lv_label_create(tool_card))
  , temperature_btn(lv_obj_create(panel_cont))
  , preset_label(lv_label_create(temperature_btn))
  , temp_selector(panel_cont, "Extrusion temperature (°C)",
		  {"180", "190", "200", "210", "220", "230", "240", ""}, 6, &ExtruderPanel::_handle_callback, this)
  , length_selector(panel_cont, "Distance (mm)",
		    {"5", "10", "15", "20", "25", "30", "35", ""}, 1, &ExtruderPanel::_handle_callback, this)
  , speed_selector(panel_cont, "Speed (mm/s)",
		   {"1", "2", "5", "10", "25", "35", "50", ""}, 2, &ExtruderPanel::_handle_callback, this)
  , load_btn(panel_cont, &load_filament_img, "Load", &ExtruderPanel::_handle_callback, this)
  , unload_btn(panel_cont, &unload_filament_img, "Unload", &ExtruderPanel::_handle_callback, this)
  , pressure_btn(panel_cont, &ks::settings, "Pressure Advance", &ExtruderPanel::_handle_callback, this)
  , cooldown_btn(panel_cont, &cooldown_img, "Cooldown", &ExtruderPanel::_handle_callback, this)
  , spoolman_btn(panel_cont, &spoolman_img, "Spoolman", &ExtruderPanel::_handle_callback, this)
  , extrude_btn(panel_cont, &extrude_img, "Extrude", &ExtruderPanel::_handle_callback, this)
  , retract_btn(panel_cont, &retract_img, "Retract", &ExtruderPanel::_handle_callback, this)
  , load_filament_macro("LOAD_FILAMENT")
  , unload_filament_macro("UNLOAD_FILAMENT")
  , cooldown_macro("SET_HEATER_TEMPERATURE HEATER=extruder TARGET=0")
{
  Config *conf = Config::get_instance();
  auto df = conf->get_json("/default_printer");
  if (!df.empty()) {
    auto v = conf->get_json(conf->df() + "default_macros/load_filament");
    if (!v.is_null()) {
      load_filament_macro = v.template get<std::string>();
    }

    v = conf->get_json(conf->df() + "default_macros/unload_filament");
    if (!v.is_null()) {
      unload_filament_macro = v.template get<std::string>();
    }

    v = conf->get_json(conf->df() + "default_macros/cooldown");
    if (!v.is_null()) {
      cooldown_macro = v.template get<std::string>();
    }
  }

  // Keep the dashboard rail, live temperatures and clock accessible.
  const int w = lv_disp_get_hor_res(nullptr), h = lv_disp_get_ver_res(nullptr);
  const bool small = w <= 480;
  lv_obj_add_flag(panel_cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(panel_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(panel_cont, w-w/10, h-h/13);
  lv_obj_align(panel_cont, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
  lv_obj_set_style_bg_opa(panel_cont, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_all(panel_cont, small ? 3 : 6, 0);
  lv_obj_set_style_pad_gap(panel_cont, small ? 4 : 8, 0);
  static lv_coord_t cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t rows[] = {LV_GRID_FR(10), LV_GRID_FR(12), LV_GRID_FR(9), LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(panel_cont, cols, rows);
  auto cell = [](lv_obj_t *obj, int col, int span, int row) {
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_STRETCH, col, span, LV_GRID_ALIGN_STRETCH, row, 1);
  };
  auto stripe = [small](lv_obj_t *obj, uint32_t color) {
    lv_obj_set_style_border_side(obj, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(obj, small ? 3 : 6, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x324a5e), LV_STATE_PRESSED);
  };
  auto icon = [h](lv_obj_t *parent, const lv_img_dsc_t *src, lv_obj_t *label) {
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(parent, 0, 0);
    auto *img = lv_img_create(parent);
    lv_img_set_src(img, src);
    lv_obj_set_style_img_recolor(img, lv_color_white(), 0);
    lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, 0);
    lv_obj_align(img, LV_ALIGN_CENTER, 0, -h/34);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, h/16);
  };
  cell(tool_card, 0, 2, 0);
  lv_obj_clear_flag(tool_card, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(tool_card, lv_color_hex(0x324a5e), 0);
  lv_obj_set_style_radius(tool_card, small ? 10 : 16, 0);
  lv_label_set_text(tool_label, "Nozzle  -- °C");
  icon(tool_card, &ks::extruder, tool_label);
  lv_obj_set_width(tool_label, LV_PCT(98));
  lv_obj_set_style_text_align(tool_label, LV_TEXT_ALIGN_CENTER, 0);
  cell(temperature_btn, 2, 1, 0);
  stripe(temperature_btn, 0xa7e100);
  icon(temperature_btn, &ks::heat_up, preset_label);
  lv_label_set_text(preset_label, "Preset 240°C");
  lv_obj_add_event_cb(temperature_btn, &ExtruderPanel::_handle_callback, LV_EVENT_CLICKED, this);
  cell(pressure_btn.get_container(), 3, 1, 0);
  stripe(pressure_btn.get_container(),0xb10080);
  cell(cooldown_btn.get_container(), 3, 1, 0);
  stripe(cooldown_btn.get_container(), 0x009384);
  cell(spoolman_btn.get_container(), 1, 1, 0);
  spoolman_btn.hide();

  cell(extrude_btn.get_container(), 0, 1, 1);
  cell(load_btn.get_container(), 1, 1, 1);
  cell(unload_btn.get_container(), 2, 1, 1);
  cell(retract_btn.get_container(), 3, 1, 1);
  stripe(extrude_btn.get_container(), 0xa7e100);
  stripe(load_btn.get_container(), 0x009384);
  stripe(unload_btn.get_container(), 0xb10080);
  stripe(retract_btn.get_container(), 0xed6500);
  load_btn.set_image(&panel_icons::arrow_down);
  unload_btn.set_image(&panel_icons::arrow_up);

  cell(length_selector.get_container(), 0, 2, 2);
  cell(speed_selector.get_container(), 2, 2, 2);
  cell(temp_selector.get_container(), 0, 4, 2);
  for (auto *selector : {&length_selector, &speed_selector, &temp_selector}) {
    auto *keys = selector->get_selector();
    lv_obj_set_height(keys, h/7);
    lv_obj_set_style_pad_row(selector->get_container(), small ? 3 : 8, 0);
    lv_obj_set_style_pad_all(keys, 0, 0);
    lv_obj_set_style_pad_column(keys, 0, 0);
    lv_obj_set_style_border_side(keys, LV_BORDER_SIDE_FULL, LV_PART_ITEMS);
    lv_obj_set_style_border_width(keys, 1, LV_PART_ITEMS);
    lv_obj_set_style_border_color(keys, lv_color_hex(0xabb6bc), LV_PART_ITEMS);
    lv_obj_set_style_border_width(keys, small ? 2 : 3, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_color(keys, lv_color_hex(0xed6500), LV_PART_ITEMS | LV_STATE_CHECKED);
  }
  presets(false);
  ws.register_notify_update(this);    
}

ExtruderPanel::~ExtruderPanel() {
  if (panel_cont != NULL) {
    lv_obj_del(panel_cont);
    panel_cont = NULL;
  }
}

void ExtruderPanel::presets(bool visible) {
  if (visible) {
    pressure_btn.hide();
    lv_obj_clear_flag(cooldown_btn.get_container(),LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(length_selector.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(speed_selector.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(temp_selector.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(temperature_btn, lv_color_hex(0x324a5e), 0);
  } else {
    cooldown_btn.hide();
    lv_obj_clear_flag(pressure_btn.get_container(),LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(temp_selector.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(length_selector.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(speed_selector.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(temperature_btn, lv_color_hex(0x13181c), 0);
  }
}

void ExtruderPanel::foreground() {
  presets(false);
  lv_obj_clear_flag(panel_cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(panel_cont);
}

void ExtruderPanel::hide() {
  lv_obj_add_flag(panel_cont, LV_OBJ_FLAG_HIDDEN);
}

void ExtruderPanel::enable_spoolman() {
  lv_obj_set_grid_cell(tool_card, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_clear_flag(spoolman_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
  spoolman_btn.enable();
}

void ExtruderPanel::consume(json& j) {
  std::lock_guard<std::mutex> lock(lv_lock);
  auto &tool = j["/params/0/toolhead/extruder"_json_pointer];
  if (tool.is_string()) active_tool = tool.get<std::string>();
  auto &status = j["/params/0"_json_pointer];
  if (!status.is_object()) return;
  for (auto &s : status.items()) {
    if (s.key().rfind("extruder",0) != 0 || !s.value().is_object()) continue;
    for (auto key : {"temperature","target"}) {
      if (s.value().contains(key)) readings[s.key()][key] = s.value()[key];
    }
  }
  auto &data = readings[active_tool];
  auto &temp = data["temperature"];
  auto &target = data["target"];
  std::string tool_name = active_tool == "extruder" ? "T0" : (active_tool.rfind("extruder", 0) == 0 ? "T" + active_tool.substr(8) : active_tool);
  std::string value = temp.is_number() ? std::to_string(temp.get<int>()) : "--";
  if (target.is_number() && target.get<int>() > 0)
    value += " / " + std::to_string(target.get<int>());
  auto label = tool_name + "  " + value + "°C";
  if (label != lv_label_get_text(tool_label)) lv_label_set_text(tool_label, label.c_str());
}

void ExtruderPanel::handle_callback(lv_event_t *e) {
  spdlog::trace("handling extruder panel callback");
  if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED) {
    lv_obj_t *selector = lv_event_get_target(e);
    uint32_t idx = lv_btnmatrix_get_selected_btn(selector);
    if (idx == LV_BTNMATRIX_BTN_NONE) return;
    const char * v = lv_btnmatrix_get_btn_text(selector, idx);

    if (selector == temp_selector.get_selector()) {
      temp_selector.set_selected_idx(idx);
      lv_label_set_text(preset_label, fmt::format("Preset {}°C", v).c_str());
      presets(false);
    }

    if (selector == length_selector.get_selector()) {
      length_selector.set_selected_idx(idx);
    }

    if (selector == speed_selector.get_selector()) {
      speed_selector.set_selected_idx(idx);
    }

    spdlog::trace("selector {} {} {}, {} {} {}", fmt::ptr(selector), idx, v,
		  fmt::ptr(temp_selector.get_selector()),
		  fmt::ptr(length_selector.get_selector()),
		  fmt::ptr(speed_selector.get_selector()));
    
  } else if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(e);

    if (btn == temperature_btn) {
      presets(lv_obj_has_flag(temp_selector.get_container(), LV_OBJ_FLAG_HIDDEN));
      return;
    }

    if (btn == extrude_btn.get_container()) {
      const char * temp = lv_btnmatrix_get_btn_text(temp_selector.get_selector(),
						   temp_selector.get_selected_idx());
      const char * len = lv_btnmatrix_get_btn_text(length_selector.get_selector(),
						   length_selector.get_selected_idx());
      const char *speed = lv_btnmatrix_get_btn_text(speed_selector.get_selector(),
						    speed_selector.get_selected_idx());
      ws.gcode_script(fmt::format("M109 S{}\nM83\nG1 E{} F{}", temp, len, std::stoi(speed) * 60));
    }

    if (btn == retract_btn.get_container()) {
      const char * temp = lv_btnmatrix_get_btn_text(temp_selector.get_selector(),
						   temp_selector.get_selected_idx());
      const char * len = lv_btnmatrix_get_btn_text(length_selector.get_selector(),
						   length_selector.get_selected_idx());
      const char *speed = lv_btnmatrix_get_btn_text(speed_selector.get_selector(),
						    speed_selector.get_selected_idx());
      ws.gcode_script(fmt::format("M109 S{}\nM83\nG1 E-{} F{}", temp, len, std::stoi(speed) * 60));
    }

    if (btn == unload_btn.get_container()) {
      if (unload_filament_macro == "_GUPPY_QUIT_MATERIAL") {
        const char *temp = lv_btnmatrix_get_btn_text(temp_selector.get_selector(),
                                                     temp_selector.get_selected_idx());
        ws.gcode_script(fmt::format("{} EXTRUDER_TEMP={}", unload_filament_macro, temp));
      } else {
        ws.gcode_script(unload_filament_macro);
      }
    }

    if (btn == load_btn.get_container()) {
      if (load_filament_macro == "_GUPPY_LOAD_MATERIAL") {
        const char *temp = lv_btnmatrix_get_btn_text(temp_selector.get_selector(),
                                                     temp_selector.get_selected_idx());
        const char *len = lv_btnmatrix_get_btn_text(length_selector.get_selector(),
                                                    length_selector.get_selected_idx());
        ws.gcode_script(fmt::format("{} EXTRUDER_TEMP={} EXTRUDE_LEN={}", load_filament_macro, temp, len));
      } else {
        ws.gcode_script(load_filament_macro);
      }
    }

    if (btn == pressure_btn.get_container() && open_pressure) open_pressure();
    if (btn == cooldown_btn.get_container()) {
      ws.gcode_script(cooldown_macro);
    }

    if (btn == spoolman_btn.get_container()) {
      spoolman_panel.foreground();
    }
  }
}
