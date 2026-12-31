#include "ks_page.h"
#include "print_status_panel.h"
#include "finetune_panel.h"
#include "state.h"
#include "utils.h"
#include "spdlog/spdlog.h"


LV_IMG_DECLARE(extruder);
LV_IMG_DECLARE(speed_up_img);
LV_IMG_DECLARE(extrude);
LV_IMG_DECLARE(clock_img);
LV_IMG_DECLARE(hourglass);
LV_IMG_DECLARE(bed);
LV_IMG_DECLARE(home_z);
LV_IMG_DECLARE(fan);
LV_IMG_DECLARE(layers_img);

LV_IMG_DECLARE(fine_tune_img);
LV_IMG_DECLARE(pause_img);
LV_IMG_DECLARE(resume);
LV_IMG_DECLARE(cancel);
LV_IMG_DECLARE(emergency);
LV_IMG_DECLARE(back);

double pi() { return std::atan(1)*4; }

PrintStatusPanel::PrintStatusPanel(KWebSocketClient &websocket_client,
				   std::mutex &lock,
				   lv_obj_t *mini_parent)
  : NotifyConsumer(lock)
  , ws(websocket_client)
  , finetune_panel(websocket_client, lock)
  , mini_print_status(mini_parent, &PrintStatusPanel::_handle_callback, this)
  , status_cont(lv_obj_create(lv_scr_act()))
  , buttons_cont(lv_obj_create(status_cont))
  , finetune_btn(buttons_cont, &fine_tune_img, "Fine Tune", &PrintStatusPanel::_handle_callback, this)
  , pause_btn(buttons_cont, &pause_img, "Pause", &PrintStatusPanel::_handle_callback, this)
  , resume_btn(buttons_cont, &resume, "Resume", &PrintStatusPanel::_handle_callback, this)
  , cancel_btn(buttons_cont, &cancel, "Cancel", &PrintStatusPanel::_handle_callback, this,
	       "Do you want to cancel the print?",
	       [&websocket_client]() {
		 spdlog::debug("cancel print prompt");
		 websocket_client.send_jsonrpc("printer.print.cancel");
	       })
  , emergency_btn(buttons_cont, &emergency, "Stop", &PrintStatusPanel::_handle_callback, this,
		  "Do you want to emergency stop?",
		  [&websocket_client]() {
		    spdlog::debug("emergency stop pressed");
		    websocket_client.send_jsonrpc("printer.emergency_stop");
		  })
  , back_btn(buttons_cont, &back, "Back", &PrintStatusPanel::_handle_callback, this)
  , thumbnail_cont(lv_obj_create(status_cont))
  , thumbnail(lv_img_create(thumbnail_cont))
  , pbar_cont(lv_obj_create(thumbnail_cont))
  , progress_bar(lv_arc_create(pbar_cont))
  , progress_label(lv_label_create(pbar_cont))
  , detail_cont(lv_obj_create(status_cont))
  , extruder_temp(detail_cont, &extruder, 100, "--")
  , bed_temp(detail_cont, &bed, 100, "--")
  , print_speed(detail_cont, &speed_up_img, 100, "0 mm/s")
  , z_offset(detail_cont, &home_z, 100, "0.0 mm")
  , flow_rate(detail_cont, &extrude, 100, "0.0 mm3/s")
  , layers(detail_cont, &layers_img, 100, "...")
  , fan0(detail_cont, &fan, 100, "0%")
  , elapsed(detail_cont, &clock_img, 100, "0s")
  , time_left(detail_cont, &hourglass, 100, "...")
  , estimated_time_s(0)
  , filament_diameter(1.75) // XXX: check config
  , extruder_target(-1)
  , heater_bed_target(-1)
{
  kspage::close(status_cont);
  lv_obj_clear_flag(status_cont, LV_OBJ_FLAG_SCROLLABLE);  
  lv_obj_set_size(status_cont, LV_PCT(100), LV_PCT(100));

  const int h = lv_disp_get_ver_res(nullptr);
  const bool small = h < 400;
  const int size = h*43/100;
  static lv_coord_t rows[] = {LV_GRID_FR(1),LV_GRID_FR(1),LV_GRID_FR(1),LV_GRID_FR(1),LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t cols[] = {LV_GRID_FR(1),LV_GRID_FR(1),LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(detail_cont, cols, rows);
  lv_obj_set_style_pad_all(detail_cont, 0, 0);
  lv_obj_set_style_pad_gap(detail_cont, small ? 4 : 10, 0);
  lv_obj_clear_flag(detail_cont, LV_OBJ_FLAG_SCROLLABLE);
  auto metric = [&](ImageLabel &item, const char *name, int x, int y, uint32_t color) {
    item.caption(name,color);
    lv_obj_set_grid_cell(item.get_container(),LV_GRID_ALIGN_STRETCH,x,1,LV_GRID_ALIGN_STRETCH,y,1);
  };
  metric(extruder_temp,"Nozzle",0,0,0xed6500);
  metric(bed_temp,"Bed",1,0,0x009384);
  metric(print_speed,"Speed",0,1,0xb10080);
  metric(flow_rate,"Flow",1,1,0x00a9ae);
  metric(layers,"Layer",0,2,0xa7e100);
  metric(z_offset,"Z offset",1,2,0x3584e4);
  metric(elapsed,"Elapsed",0,3,0xed6500);
  metric(time_left,"Remaining",1,3,0x009384);
  metric(fan0,"Fan",0,4,0xb10080);
  job_state = lv_label_create(detail_cont);
  lv_label_set_text(job_state,"Ready");
  lv_obj_set_grid_cell(job_state,LV_GRID_ALIGN_START,1,1,LV_GRID_ALIGN_CENTER,4,1);
  lv_obj_set_style_text_font(job_state,small?&lv_font_montserrat_12:&lv_font_montserrat_20,0);

  static lv_coord_t main_rows[] = {LV_GRID_FR(3), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t main_cols[] = {LV_GRID_FR(42), LV_GRID_FR(58), LV_GRID_TEMPLATE_LAST};
  lv_obj_set_style_pad_all(status_cont, small?4:8, 0);
  lv_obj_set_style_pad_gap(status_cont, small?5:10, 0);
  lv_obj_set_grid_dsc_array(status_cont,main_cols,main_rows);
  lv_obj_set_grid_cell(thumbnail_cont,LV_GRID_ALIGN_STRETCH,0,1,LV_GRID_ALIGN_STRETCH,0,1);
  lv_obj_set_grid_cell(detail_cont,LV_GRID_ALIGN_STRETCH,1,1,LV_GRID_ALIGN_STRETCH,0,1);
  lv_obj_set_grid_cell(buttons_cont,LV_GRID_ALIGN_STRETCH,0,2,LV_GRID_ALIGN_STRETCH,1,1);
  lv_obj_clear_flag(thumbnail_cont,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(thumbnail_cont,0,0);
  filename_label=lv_label_create(thumbnail_cont);
  lv_label_set_text(filename_label,"");
  lv_obj_set_width(filename_label,LV_PCT(97));
  lv_label_set_long_mode(filename_label,LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(filename_label,LV_TEXT_ALIGN_CENTER,0);
  lv_obj_align(filename_label,LV_ALIGN_TOP_MID,0,4);
  lv_obj_set_size(pbar_cont,size,size);
  lv_obj_set_style_pad_all(pbar_cont,0,0);
  lv_obj_clear_flag(pbar_cont,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(pbar_cont,LV_ALIGN_CENTER,0,h/30);
  lv_obj_set_size(progress_bar,size,size);
  lv_obj_center(progress_bar);
  lv_arc_set_rotation(progress_bar,270);
  lv_arc_set_bg_angles(progress_bar,0,360);
  lv_arc_set_range(progress_bar,0,100);
  lv_arc_set_value(progress_bar,0);
  lv_obj_remove_style(progress_bar,nullptr,LV_PART_KNOB);
  lv_obj_set_style_arc_width(progress_bar,small?7:11,LV_PART_MAIN);
  lv_obj_set_style_arc_width(progress_bar,small?7:11,LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(progress_bar,lv_color_hex(0x324a5e),LV_PART_MAIN);
  lv_obj_set_style_arc_color(progress_bar,lv_color_hex(0x009384),LV_PART_INDICATOR);
  lv_obj_clear_flag(progress_bar,LV_OBJ_FLAG_CLICKABLE);
  lv_label_set_text(progress_label,"0%");
  lv_obj_set_style_text_font(progress_label,small?&lv_font_montserrat_20:&lv_font_montserrat_40,0);
  lv_obj_center(progress_label);
  lv_obj_add_flag(thumbnail,LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(thumbnail);
  lv_obj_set_style_pad_all(buttons_cont,0,0);
  lv_obj_set_style_pad_column(buttons_cont,6,0);
  lv_obj_set_flex_flow(buttons_cont,LV_FLEX_FLOW_ROW);
  lv_obj_clear_flag(buttons_cont,LV_OBJ_FLAG_SCROLLABLE);
  for (auto *item : {&finetune_btn,&pause_btn,&resume_btn,&cancel_btn}) {
    lv_obj_set_size(item->get_container(),1,LV_PCT(100));
    lv_obj_set_flex_grow(item->get_container(),1);
  }
  // Emergency stop and Back are always available in the left rail.
  emergency_btn.hide();
  back_btn.hide();
  ws.register_notify_update(this);
}

PrintStatusPanel::~PrintStatusPanel() {
  if (status_cont != NULL) {
    lv_obj_del(status_cont);
    status_cont = NULL;
  }

  ws.unregister_notify_update(this);
}

void PrintStatusPanel::foreground() {
  // populate();
  kspage::open(status_cont, back_btn.get_container(), "Print Status");
}

void PrintStatusPanel::background() {
  kspage::close(status_cont);
}

void PrintStatusPanel::reset() {
  lv_arc_set_value(progress_bar, 0);
  lv_label_set_text(progress_label, "0%");
  print_speed.update_label("0 mm/s");
  flow_rate.update_label("0.0 mm3/s");
  elapsed.update_label("0s");
  time_left.update_label("...");
  estimated_time_s = 0;

  auto v = State::get_instance()
    ->get_data("/printer_state/configfile/config/extruder/filament_diameter"_json_pointer);
  filament_diameter = v.is_null() ? 1.750 : std::stod(v.template get<std::string>());
  extruder_target = -1;
  heater_bed_target = -1;

  lv_obj_add_flag(thumbnail,LV_OBJ_FLAG_HIDDEN);
  lv_obj_center(progress_label);
  lv_label_set_text(filename_label,"");
  current_file = nullptr;
  // free src
  lv_img_set_src(thumbnail, NULL);
  // hack to color in empty space.
  ((lv_img_t*)thumbnail)->src_type = LV_IMG_SRC_SYMBOL;

  mini_print_status.reset();
}

void PrintStatusPanel::init(json &fans) {
  fan_speeds.clear();
  std::vector<std::string> values;
  for (auto &f : fans.items()) {
    std::string fan_name = f.key();

    auto fan_value = State::get_instance()
      ->get_data(json::json_pointer(fmt::format("/printer_state/{}/value", fan_name)));    
    if (!fan_value.is_null()) {
      int v = static_cast<int>(fan_value.template get<double>() * 100);
      fan_speeds.insert({fan_name, v});
      values.push_back(fmt::format("{}%", v));
    }

    fan_value = State::get_instance()
      ->get_data(json::json_pointer(fmt::format("/printer_state/{}/speed", fan_name)));
    if (!fan_value.is_null()) {
      int v = static_cast<int>(fan_value.template get<double>() * 100);
      fan_speeds.insert({fan_name, v});
      values.push_back(fmt::format("{}%", v));
    }
  }

  fan0.update_label(fmt::format("{}", fmt::join(values, ", ")).c_str());

  reset();
  populate();
  json &pstat_state = State::get_instance()
    ->get_data("/printer_state/print_stats/state"_json_pointer);
  if (!pstat_state.is_null()) {
    auto pstatus = pstat_state.template get<std::string>();
    if (pstatus != "printing" && pstatus != "paused") {
      mini_print_status.hide();
    }
    set_state(pstatus);
  } else {
    mini_print_status.show();
  }
  
}

void PrintStatusPanel::populate() {
  State* s = State::get_instance();
  json& printfile = s->get_data("/printer_state/print_stats/filename"_json_pointer);
  if (!printfile.is_null()) {
    const std::string fname = printfile.template get<std::string>();
    lv_label_set_text(filename_label, fname.c_str());
    if (fname.length() > 0) {
      json fname_input = {{"filename", fname }};
      ws.send_jsonrpc("server.files.metadata", fname_input,
		      [fname, this](json &d) { this->handle_metadata(fname, d); });

      mini_print_status.show();
    }
  }

  auto& pstate = s->get_data("/printer_state/print_stats/state"_json_pointer);
  if (!pstate.is_null() && pstate.template get<std::string>() == "paused") {
    lv_obj_clear_flag(resume_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(pause_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(resume_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(pause_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
  }

  auto read = [s](const char *path) {
    auto v=s->get_data(json::json_pointer(path));
    return v.is_number()?v.get<int>():-1;
  };
  nozzle_now=read("/printer_state/extruder/temperature");
  bed_now=read("/printer_state/heater_bed/temperature");
  extruder_target=read("/printer_state/extruder/target");
  heater_bed_target=read("/printer_state/heater_bed/target");
  temperatures();
  auto info=s->get_data("/printer_state/print_stats/info"_json_pointer);
  update_layers(info);
  int duration=read("/printer_state/print_stats/print_duration");
  if(duration>=0) update_time_progress(duration);
  int speed=read("/printer_state/motion_report/live_velocity");
  if(speed>=0) print_speed.update_label(fmt::format("{} mm/s",speed).c_str());
  // progress percentage
  auto v = s->get_data("/printer_state/virtual_sdcard/progress"_json_pointer);
  if (!v.is_null()) {
    int new_value = static_cast<int>(v.template get<double>() * 100);
    lv_arc_set_value(progress_bar, new_value);
    lv_label_set_text(progress_label, fmt::format("{}%", new_value).c_str());
    mini_print_status.update_progress(new_value);
  }

  v = s->get_data(
      "/printer_state/gcode_move/homing_origin/2"_json_pointer);
  if (!v.is_null()) {
    z_offset.update_label(fmt::format("{:.5} mm", v.template get<double>()).c_str());
  }
}

void PrintStatusPanel::handle_metadata(const std::string &gcode_file, json &j) {
  auto eta = j["/result/estimated_time"_json_pointer];
  if (!eta.is_null()) {
    estimated_time_s = static_cast<uint32_t>(eta.template get<float>());
    spdlog::trace("updated eta {}", estimated_time_s);        

    json &v = State::get_instance()->get_data("/printer_state/print_stats/print_duration"_json_pointer);
    if (!v.is_null()) {
      uint32_t passed = static_cast<uint32_t>(v.template get<float>());
      spdlog::trace("updated time progress in handle metadata, passed {}", passed);

      std::lock_guard<std::mutex> lock(lv_lock);
      update_time_progress(passed);
    }
  }

  current_file = j["/result"_json_pointer];

  auto width_scale = (double)lv_disp_get_hor_res(NULL) / 800.0;
  auto thumb_detail = KUtils::get_thumbnail(gcode_file, j, width_scale);
  std::string fullpath = thumb_detail.first;
  if (fullpath.length() > 0) {
    spdlog::trace("thumb path: {}", fullpath);
    std::lock_guard<std::mutex> lock(lv_lock);
    const std::string img_path = "A:" + fullpath;

    auto screen_width = lv_disp_get_hor_res(NULL);
    uint32_t normalized_thumb_scale = ((0.13 * (double)screen_width) / (double)thumb_detail.second) * 256;
    lv_img_set_src(thumbnail, img_path.c_str());
    lv_img_set_zoom(thumbnail, normalized_thumb_scale);
    lv_img_set_size_mode(thumbnail,LV_IMG_SIZE_MODE_REAL);
    lv_obj_align(thumbnail,LV_ALIGN_CENTER,0,-lv_disp_get_ver_res(nullptr)/80);
    lv_obj_align(progress_label,LV_ALIGN_CENTER,0,lv_disp_get_ver_res(nullptr)/9);
    lv_obj_clear_flag(thumbnail,LV_OBJ_FLAG_HIDDEN);
    mini_print_status.update_img(img_path, thumb_detail.second);
  }
}


void PrintStatusPanel::consume(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);

  auto printfile = j["/params/0/print_stats/filename"_json_pointer];
  if (!printfile.is_null()) {
    // filename change indicates a start of a print
    reset();
    populate();
    foreground(); // auto move to front when print is detected
  }

  auto& pstate = j["/params/0/print_stats/state"_json_pointer];
  if (!pstate.is_null()) {
    auto print_status = pstate.template get<std::string>();
    if (print_status != "printing" && print_status != "paused") {
      mini_print_status.hide();
    } else {
      mini_print_status.show();
    }

    set_state(print_status);
  }

  auto v = j["/params/0/extruder/target"_json_pointer];
  if (!v.is_null()) {
    extruder_target = v.template get<int>();
  }

  v = j["/params/0/heater_bed/target"_json_pointer];
  if (!v.is_null()) {
    heater_bed_target = v.template get<int>();
  }  
  
  v = j["/params/0/extruder/temperature"_json_pointer];
  if(v.is_number()) nozzle_now=v.get<int>();
  v = j["/params/0/heater_bed/temperature"_json_pointer];
  if(v.is_number()) bed_now=v.get<int>();
  temperatures();

  // speed
  auto speed = j["/params/0/motion_report/live_velocity"_json_pointer];
  if (!speed.is_null()) {
    int s = static_cast<int>(speed.template get<double>());
    print_speed.update_label((std::to_string(s) + " mm/s").c_str());
  }
  
  // zoffset
  v = j["/params/0/gcode_move/homing_origin/2"_json_pointer];
  if (!v.is_null()) {
    z_offset.update_label(fmt::format("{:.5} mm", v.template get<double>()).c_str());
  }

  std::vector<std::string> values;
  for (auto &f : fan_speeds) {
    std::string fan_name = f.first;

    int fv = f.second;
    auto fan_value = j[json::json_pointer(fmt::format("/params/0/{}/value", fan_name))];
    if (!fan_value.is_null()) {
      fv = static_cast<int>(fan_value.template get<double>() * 100);
      f.second = fv;
    }

    fan_value = j[json::json_pointer(fmt::format("/params/0/{}/speed", fan_name))];
    if (!fan_value.is_null()) {
      fv = static_cast<int>(fan_value.template get<double>() * 100);
      f.second = fv;
    }
    values.push_back(fmt::format("{}%", fv));
  }

  fan0.update_label(fmt::format("{}", fmt::join(values, ", ")).c_str());

  // progress
  v = j["/params/0/print_stats/print_duration"_json_pointer];
  if (!v.is_null()) {
    uint32_t passed = static_cast<uint32_t>(v.template get<float>());
    update_time_progress(passed);
  }

  // progress percentage
  v = j["/params/0/virtual_sdcard/progress"_json_pointer];
  if (!v.is_null()) {
    int new_value = static_cast<int>(v.template get<double>() * 100);
    lv_arc_set_value(progress_bar, new_value);
    lv_label_set_text(progress_label, fmt::format("{}%", new_value).c_str());
    mini_print_status.update_progress(new_value);
  }

  v = j["/params/0/motion_report/live_extruder_velocity"_json_pointer];
  if (!v.is_null()) {
    double flow = pi() / 4 * std::pow(filament_diameter, 2) * v.template get<double>();
    flow_rate.update_label(fmt::format("{:.1f} mm3/s", flow > 0.0 ? flow : 0.0).c_str());
  }

  v = j["/params/0/pause_resume/is_paused"_json_pointer];
  if (!v.is_null()) {
    bool is_paused = v.template get<bool>();
    if (is_paused) {
      resume_btn.enable();
      lv_obj_clear_flag(resume_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
      
      pause_btn.disable();
      lv_obj_add_flag(pause_btn.get_container(), LV_OBJ_FLAG_HIDDEN);

    } else {
      pause_btn.enable();
      lv_obj_clear_flag(pause_btn.get_container(), LV_OBJ_FLAG_HIDDEN);      

      resume_btn.disable();
      lv_obj_add_flag(resume_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
    }
  }

  // layers
  v = j["/params/0/print_stats/info"_json_pointer];
  if (!v.is_null()) update_layers(v);
}

void PrintStatusPanel::handle_callback(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);
  if (btn == back_btn.get_container()) {
    kspage::close(status_cont);

  } else if (btn == emergency_btn.get_container()) {
    ws.send_jsonrpc("printer.emergency_stop");
  } else if (btn == pause_btn.get_container()) {
    ws.send_jsonrpc("printer.print.pause");
    pause_btn.disable();

  } else if (btn == resume_btn.get_container()) {
    ws.send_jsonrpc("printer.print.resume");
    resume_btn.disable();
  } else if (btn == cancel_btn.get_container()) {
    ws.send_jsonrpc("printer.print.cancel");
  } else if (btn == finetune_btn.get_container()) {
    finetune_panel.foreground();
  } else if (btn == mini_print_status.get_container()) {
    foreground();
  }
}

void PrintStatusPanel::update_time_progress(uint32_t time_passed) {
    int32_t remaining = estimated_time_s > time_passed ? estimated_time_s - time_passed : -1;
    if (remaining < 0) {
      // XXX: better estimate
      time_left.update_label("...");
    } else {
      auto eta_str = KUtils::eta_string(remaining);
      time_left.update_label(eta_str.c_str());
      mini_print_status.update_eta(eta_str);
    }

    elapsed.update_label(KUtils::eta_string(time_passed).c_str());
}

void PrintStatusPanel::update_layers(json &info) {
  const int n=current_layer(info), total=max_layer(info);
  layers.update_label(total>0 ? fmt::format("{} / {}",n,total).c_str() : n>0 ? std::to_string(n).c_str() : "--");
}

int PrintStatusPanel::max_layer(json &info) {
  if (!info.is_null()) {
    auto v = info["/total_layer"_json_pointer];
    if (!v.is_null()) {
      return v.template get<int>();
    }
  }

  if (!current_file.is_null()) {
    auto v = current_file["/layer_count"_json_pointer];
    if (!v.is_null()) {
      return v.template get<int>();
    } else {
      auto first_layer_height = current_file["/first_layer_height"_json_pointer];
      auto layer_height = current_file["/layer_height"_json_pointer];
      auto object_height = current_file["/object_height"_json_pointer];

      if (!first_layer_height.is_null() && !layer_height.is_null() && !object_height.is_null()) {
        auto layer = static_cast<int>(std::ceil((object_height.template get<double>() - first_layer_height.template get<double>()) / layer_height.template get<double>() + 1));
        return layer > 0 ? layer : 0;
      }
    }
  }
  return 0;
}

int PrintStatusPanel::current_layer(json &info) {
  if (!info.is_null()) {
    auto v = info["/current_layer"_json_pointer];
    if (!v.is_null()) {
      return v.template get<int>();
    }
  }

  if (!current_file.is_null()) {
    State *s = State::get_instance();
    auto pd = s->get_data("/printer_state/print_stats/print_duration"_json_pointer);
    auto zpos = s->get_data("/printer_state/gcode_move/gcode_position/2"_json_pointer);

    auto first_layer_height = current_file["/first_layer_height"_json_pointer];
    auto layer_height = current_file["/layer_height"_json_pointer];

    if (!pd.is_null()
        && pd.template get<int>() > 0
        && !zpos.is_null()
        && !first_layer_height.is_null()
        && !layer_height.is_null()) {
      auto layer = static_cast<int>(std::ceil((zpos.template get<double>() - first_layer_height.template get<double>()) / layer_height.template get<double>() + 1));
      auto total = max_layer(info);
      if (layer > total) {
        return total;
      }

      if (layer > 0) {
        return layer;
      }
    }
  }

  return 0;
}

FineTunePanel &PrintStatusPanel::get_finetune_panel() {
  return finetune_panel;
}

void PrintStatusPanel::temperatures() {
  auto reading=[](int value,int target) -> std::string {
    if (value < 0) return "--";
    return target>0 ? fmt::format("{} / {}°C",value,target) : fmt::format("{}°C",value);
  };
  extruder_temp.update_label(reading(nozzle_now,extruder_target).c_str());
  bed_temp.update_label(reading(bed_now,heater_bed_target).c_str());
}
void PrintStatusPanel::set_state(const std::string &state) {
  mini_print_status.update_status(state);
  std::string label=state;
  if (!label.empty() && label[0]>='a' && label[0]<='z') label[0]-=32;
  lv_label_set_text(job_state,label.c_str());
  const uint32_t color=state=="paused"?0xf9a825:state=="error"||state=="cancelled"?0xff5050:0x39c7ad;
  lv_obj_set_style_text_color(job_state,lv_color_hex(color),0);
  lv_obj_set_style_arc_color(progress_bar,lv_color_hex(color),LV_PART_INDICATOR);
}
