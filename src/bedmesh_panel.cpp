#include "ks_page.h"
#include "bedmesh_panel.h"
#include "state.h"
#include "spdlog/spdlog.h"

#include <vector>
#include <cmath>
#include <algorithm>
#include <string>

LV_IMG_DECLARE(back);
LV_IMG_DECLARE(delete_img);
LV_IMG_DECLARE(bedmesh_img);
LV_IMG_DECLARE(sd_img);




BedMeshPanel::BedMeshPanel(KWebSocketClient &c, std::mutex &l)
  : NotifyConsumer(l)
  , ws(c)
  , cont(lv_obj_create(lv_scr_act()))
  , prompt(lv_obj_create(lv_scr_act()))
  , top_cont(lv_obj_create(cont))
  , mesh_table(lv_obj_create(top_cont))
  , profile_cont(lv_obj_create(top_cont))
  , profile_table(lv_table_create(profile_cont))
  , profile_info(lv_table_create(profile_cont))
  , controls_cont(lv_obj_create(cont))
  , save_btn(controls_cont, &sd_img, "Save Profile", &BedMeshPanel::_handle_callback, this)
  , clear_btn(controls_cont, &delete_img, "Clear Profile", &BedMeshPanel::_handle_callback, this)
  , calibrate_btn(controls_cont, &bedmesh_img, "Calibrate", &BedMeshPanel::_handle_callback, this)
  , back_btn(controls_cont, &back, "Back", &BedMeshPanel::_handle_callback, this)
  , msgbox(lv_obj_create(prompt))
  , input(lv_textarea_create(msgbox))
  , kb(lv_keyboard_create(prompt))
{
  kspage::close(cont);
  
  lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_pad_all(cont, 0, 0);
  lv_obj_set_style_pad_row(cont, 0, 0);
  
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_grow(top_cont, 1);

  const int w = lv_disp_get_hor_res(nullptr), h = lv_disp_get_ver_res(nullptr);
  const bool small = w <= 480;
  lv_obj_set_width(top_cont, LV_PCT(100));
  lv_obj_set_style_pad_all(top_cont, 5, 0);
  lv_obj_clear_flag(top_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(mesh_table, LV_PCT(54), LV_PCT(100));
  lv_obj_set_style_pad_all(mesh_table, 0, 0);
  lv_obj_clear_flag(mesh_table, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(mesh_table, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_add_event_cb(mesh_table, &BedMeshPanel::_mesh_draw_cb, LV_EVENT_DRAW_MAIN, this);
  lv_obj_set_size(profile_cont, LV_PCT(44), LV_PCT(100));
  lv_obj_align(profile_cont, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_set_style_pad_all(profile_cont, 0, 0);
  lv_obj_set_style_pad_row(profile_cont, 5, 0);
  lv_obj_set_flex_flow(profile_cont, LV_FLEX_FLOW_COLUMN);
  profile_heading = lv_label_create(profile_cont);
  lv_label_set_text(profile_heading, "No active profile");
  lv_obj_set_width(profile_heading, LV_PCT(100));
  lv_label_set_long_mode(profile_heading, LV_LABEL_LONG_DOT);
  lv_obj_move_to_index(profile_heading, 0);
  stats = lv_label_create(profile_cont);
  lv_label_set_text(stats, "No height data");
  lv_obj_set_style_text_color(stats, lv_color_hex(0xbacbd7), 0);
  lv_obj_move_to_index(stats, 1);
  const int tw = (w-w/10-10)*44/100 - 4;
  for (auto *table : {profile_table,profile_info}) {
    lv_obj_set_width(table, LV_PCT(100));
    lv_obj_set_style_pad_all(table, 0, 0);
    lv_obj_set_style_pad_hor(table, small ? 2 : 6, LV_PART_ITEMS);
    lv_obj_set_style_pad_ver(table, small ? 4 : 7, LV_PART_ITEMS);
    lv_obj_set_style_text_font(table, small ? &lv_font_montserrat_10 : &lv_font_montserrat_14, LV_PART_ITEMS);
  }
  lv_table_set_col_width(profile_table, 0, tw*6/10);
  lv_table_set_col_width(profile_table, 1, tw/5);
  lv_table_set_col_width(profile_table, 2, tw/5);
  lv_obj_set_height(profile_table, h/5);
  lv_table_set_col_width(profile_info, 0, tw*45/100);
  lv_table_set_col_width(profile_info, 1, tw*55/100);
  lv_obj_set_height(profile_info, h*30/100);
  lv_obj_add_flag(profile_info, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(profile_table, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_event_cb(profile_table, &BedMeshPanel::_handle_profile_action, LV_EVENT_VALUE_CHANGED, this);

  lv_obj_set_size(controls_cont, LV_PCT(100), h/4);
  lv_obj_set_style_pad_all(controls_cont, 3, 0);
  lv_obj_set_style_pad_column(controls_cont, 6, 0);
  lv_obj_set_flex_flow(controls_cont, LV_FLEX_FLOW_ROW);
  lv_obj_clear_flag(controls_cont, LV_OBJ_FLAG_SCROLLABLE);
  for (auto *b : {&save_btn,&clear_btn,&calibrate_btn}) {
    lv_obj_set_size(b->get_container(), 1, LV_PCT(100));
    lv_obj_set_flex_grow(b->get_container(), 1);
  }
  save_btn.disable();
  // prompt
  lv_obj_set_style_pad_all(prompt, 0, 0);
  lv_obj_set_size(prompt, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(prompt, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(prompt, LV_OBJ_FLAG_HIDDEN);  
  lv_obj_set_style_bg_opa(prompt, LV_OPA_70, 0);

  lv_textarea_set_one_line(input, true);
  lv_obj_set_width(input, LV_PCT(100));
  
  // lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_flex_flow(msgbox, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_flex_align(msgbox, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(msgbox, 25, 0);
  
  lv_obj_clear_flag(msgbox, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_set_size(msgbox, LV_PCT(60), LV_PCT(40));
  lv_obj_set_style_border_width(msgbox, 2, 0);
  lv_obj_set_style_bg_color(msgbox, lv_color_hex(0x13181c), 0);
  lv_obj_align(msgbox, LV_ALIGN_TOP_MID, 0, 20);

  lv_obj_t * label = NULL;

  label = lv_label_create(msgbox);
  lv_obj_set_width(label, LV_PCT(100));
  lv_label_set_text(label, "Saving the profile will restart the printer.");

  lv_obj_t *prompt_save_btn = lv_btn_create(msgbox);
  lv_obj_t *prompt_cancel_btn = lv_btn_create(msgbox);

  label = lv_label_create(prompt_save_btn);
  lv_label_set_text(label, "Save");

  label = lv_label_create(prompt_cancel_btn);
  lv_label_set_text(label, "Cancel");
  lv_obj_center(label);

  lv_obj_add_event_cb(prompt_save_btn, &BedMeshPanel::_handle_prompt_save, LV_EVENT_CLICKED, this);

  lv_obj_add_event_cb(prompt_cancel_btn, &BedMeshPanel::_handle_prompt_cancel, LV_EVENT_CLICKED, this);

  lv_obj_add_event_cb(input, &BedMeshPanel::_handle_kb_input, LV_EVENT_ALL, this);
  lv_keyboard_set_textarea(kb, input);

  lv_obj_move_background(prompt);

  ws.register_notify_update(this);
}

BedMeshPanel::~BedMeshPanel() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }

  if (prompt != NULL) {
    lv_obj_del(prompt);
    prompt = NULL;
  }
}

void BedMeshPanel::consume(json &j) {
  auto bm = j["/params/0/bed_mesh"_json_pointer];
  if (!bm.is_null()) {
    spdlog::trace("bedmesh panel consume {}",  bm["/profiles"_json_pointer].dump());
    refresh_views_with_lock(bm);
  }
}

void BedMeshPanel::refresh_views_with_lock(json &bm) {
  std::lock_guard<std::mutex> lock(lv_lock); // more grandular?
  refresh_views(bm);
}

void BedMeshPanel::refresh_views(json &bm) {  
  if (!bm.is_null()) {
    auto &state = State::get_instance()->get_data("/printer_state/bed_mesh"_json_pointer);
    auto field = [&](const char *key) -> json {
      if (bm.contains(key)) return bm[key];
      if (state.is_object() && state.contains(key)) return state[key];
      return nullptr;
    };
    auto name = field("profile_name");
    active_profile = name.is_string() ? name.get<std::string>() : "";
    auto data = field("probed_matrix");
    mesh.clear();
    size_t columns = 0;
    if (data.is_array()) for (auto &row : data) {
      if (!row.is_array() || row.empty() || (columns && columns != row.size()) ||
          !std::all_of(row.begin(),row.end(),[](const json &v){return v.is_number() && std::isfinite(v.get<double>());})) {
        mesh.clear(); break;
      }
      columns = row.size();
      mesh.push_back(row.get<std::vector<double>>());
    }
    lv_obj_add_flag(profile_info, LV_OBJ_FLAG_HIDDEN);
    if (!active_profile.empty()) refresh_profile_info(active_profile);
    lv_label_set_text(profile_heading, active_profile.empty() ? (mesh.empty() ? "No active profile" : "Unsaved mesh") : active_profile.c_str());
    if (!mesh.empty()) {
      save_btn.enable();
      double low=mesh.front().front(), high=low;
      for (const auto &row : mesh) for (double z : row) { low=std::min(low,z); high=std::max(high,z); }
      scale_mm = std::max({0.05,std::abs(low),std::abs(high)});
      lv_label_set_text(stats,fmt::format("{} x {}   Range {:.3f} mm\nLow {:.3f}   High {:.3f}",columns,mesh.size(),high-low,low,high).c_str());
    } else {
      save_btn.disable();
      lv_label_set_text(stats,"No height data");
    }
    lv_obj_invalidate(mesh_table);
    size_t row_idx = 0;
    // populate profiles tables
    auto profiles = bm["/profiles"_json_pointer];
    if (profiles.is_null()) {
      profiles = State::get_instance()->get_data("/printer_state/bed_mesh/profiles"_json_pointer);
    }

    spdlog::trace("active {}, profiles is {}", active_profile, profiles.dump());

    if (profiles.size() > 0) {
      lv_obj_clear_flag(profile_table, LV_OBJ_FLAG_HIDDEN);
      
      row_idx = 0;
      for (auto &el : profiles.items()) {
	lv_table_clear_cell_ctrl(profile_table, row_idx, 0, LV_TABLE_CELL_CTRL_MERGE_RIGHT);
      
	bool is_active = el.key() == active_profile;
	if (is_active) {
	  lv_table_add_cell_ctrl(profile_table, row_idx, 0, LV_TABLE_CELL_CTRL_MERGE_RIGHT);
	  lv_table_set_cell_value(profile_table, row_idx, 1, "");
	} else {
	  lv_table_set_cell_value(profile_table, row_idx, 1, LV_SYMBOL_UPLOAD);
	}

	lv_table_set_cell_value(profile_table, row_idx, 0, el.key().c_str());
	lv_table_set_cell_value(profile_table, row_idx, 2, LV_SYMBOL_CLOSE);
	row_idx++;
      }
      lv_table_set_row_cnt(profile_table, row_idx);
    } else {
      // no profiles, hide profile table
      lv_obj_add_flag(profile_table, LV_OBJ_FLAG_HIDDEN);      
    }
  }  
}

void BedMeshPanel::refresh_profile_info(std::string profile) {
  const auto &profiles = State::get_instance()->get_data("/printer_state/bed_mesh/profiles"_json_pointer);
  if (!profiles.contains(profile) || !profiles.at(profile).contains("mesh_params")) return;
  const auto &params = profiles.at(profile).at("mesh_params");
  int row = 0;
  auto record = [&](const char *label, std::string value) {
    lv_table_set_cell_value(profile_info,row,0,label);
    lv_table_set_cell_value(profile_info,row++,1,value.c_str());
  };
  if (params.contains("algo") && params.at("algo").is_string()) record("Algorithm",params.at("algo").get<std::string>());
  for (std::string a : {"x","y"}) {
    auto lo="min_"+a, hi="max_"+a;
    if (params.contains(lo) && params.contains(hi) && params.at(lo).is_number() && params.at(hi).is_number())
      record(a=="x"?"X limits":"Y limits",fmt::format("{:.1f} - {:.1f}",params.at(lo).get<double>(),params.at(hi).get<double>()));
  }
  if (params.contains("tension") && params.at("tension").is_number()) record("Tension",fmt::format("{:.2f}",params.at("tension").get<double>()));
  if (row) { lv_table_set_row_cnt(profile_info,row); lv_obj_clear_flag(profile_info,LV_OBJ_FLAG_HIDDEN); }
}

void BedMeshPanel::foreground() {
  auto bm = State::get_instance()->get_data("/printer_state/bed_mesh"_json_pointer);
  spdlog::trace("bm {}", bm.dump());
  refresh_views(bm);
  
  kspage::open(cont, back_btn.get_container(), "Heightmap");
}

void BedMeshPanel::handle_callback(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);
  if (btn == save_btn.get_container()) {
    spdlog::trace("mesh save pressed");
    lv_obj_clear_flag(prompt, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN);

    if (active_profile.length() > 0) {
      lv_textarea_set_text(input, active_profile.c_str());
    }
    
    lv_obj_move_foreground(prompt);
    
  } else if (btn == clear_btn.get_container()) {
    spdlog::trace("mesh clear pressed");
    ws.gcode_script("BED_MESH_CLEAR");
    
  } else if (btn == calibrate_btn.get_container()) {
    spdlog::trace("mesh calibrate pressed");
    auto v = State::get_instance()
      ->get_data("/printer_state/toolhead/homed_axes"_json_pointer);
    if (!v.is_null()) {
      if (v.template get<std::string>() == "xy") {
	ws.gcode_script("BED_MESH_CALIBRATE");
	return;
      }
    }
    ws.gcode_script("G28 X Y Z\nBED_MESH_CALIBRATE");

  } else if (btn == back_btn.get_container()) {
    spdlog::trace("back button pressed");
    kspage::close(cont);
  }
}

void BedMeshPanel::handle_profile_action(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if(code == LV_EVENT_VALUE_CHANGED) {
    uint16_t row;
    uint16_t col;

    lv_table_get_selected_cell(profile_table, &row, &col);
    uint16_t row_count = lv_table_get_row_cnt(profile_table);
    if (row == LV_TABLE_CELL_NONE || col == LV_TABLE_CELL_NONE || row >= row_count) {
      return;
    }
    const char *selected = lv_table_get_cell_value(profile_table, row, col);    
    const char *profile_name = lv_table_get_cell_value(profile_table, row, 0);
    spdlog::trace("selected {}, {}, value {}", row, col, profile_name);
    if (col == 2) {
      // delete profile
      spdlog::trace("delete mesh {}", profile_name);
      ws.gcode_script(fmt::format("BED_MESH_PROFILE REMOVE=\"{}\"\nSAVE_CONFIG", profile_name));
    } else if (col == 1 && selected != NULL && strlen(selected) != 0) {
      // load profile
      spdlog::trace("selected {}, load mesh {}", strlen(selected), profile_name);
      ws.gcode_script(fmt::format("BED_MESH_PROFILE LOAD=\"{}\"", profile_name));

      // // populate profile info
      // refresh_profile_info(profile_name);
    } else if (col == 0) {
      // display mesh info and refresh bed mesh matrix
    }
      
  }
}

void BedMeshPanel::handle_prompt_save(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if(code == LV_EVENT_CLICKED) {
    const char *profile_name = lv_textarea_get_text(input);
    if (profile_name == NULL || strlen(profile_name) == 0) {
      return;
    }

    ws.gcode_script(fmt::format("BED_MESH_PROFILE SAVE=\"{}\"\nSAVE_CONFIG", profile_name));

    lv_textarea_set_text(input, "");
    lv_obj_add_flag(prompt, LV_OBJ_FLAG_HIDDEN);  
    lv_obj_move_background(prompt);
  }  
}

void BedMeshPanel::handle_prompt_cancel(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if(code == LV_EVENT_CLICKED) {
    lv_obj_add_flag(prompt, LV_OBJ_FLAG_HIDDEN);  
    lv_obj_move_background(prompt);
  }
}


void BedMeshPanel::handle_kb_input(lv_event_t *e)
{
  const lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_READY) {
    const char *profile_name = lv_textarea_get_text(input);
    if (profile_name == NULL || strlen(profile_name) == 0) {
      return;
    }

    ws.gcode_script(fmt::format("BED_MESH_PROFILE SAVE=\"{}\"\nSAVE_CONFIG", profile_name));

    lv_textarea_set_text(input, "");
    lv_obj_add_flag(prompt, LV_OBJ_FLAG_HIDDEN);  
    lv_obj_move_background(prompt);
  }
}

void BedMeshPanel::mesh_draw_cb(lv_event_t *e) {
  auto *ctx = lv_event_get_draw_ctx(e);
  lv_area_t area;
  lv_obj_get_coords(mesh_table, &area);
  int width=lv_area_get_width(&area), height=lv_area_get_height(&area);
  const int band = height < 230 ? 18 : 24;
  auto text = [&](lv_area_t a, const char *str, const lv_font_t *font, uint32_t color) {
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.align=LV_TEXT_ALIGN_CENTER; d.color=lv_color_hex(color); d.font=font;
    a.y1 += (lv_area_get_height(&a)-lv_font_get_line_height(font))/2;
    lv_draw_label(ctx,&d,&a,str,nullptr);
  };
  if (mesh.empty()) { text(area,"No active mesh",&lv_font_montserrat_14,0xbacbd7); return; }
  auto line=area;
  line.y2=line.y1+band-1;
  text(line,"REAR    /    Z offset (mm)",&lv_font_montserrat_12,0xbacbd7);
  line.y2=area.y2; line.y1=line.y2-band+1;
  text(line,"FRONT",&lv_font_montserrat_12,0xbacbd7);
  const int nr=mesh.size(), nc=mesh.front().size();
  height-=2*band;
  lv_draw_rect_dsc_t d;
  lv_draw_rect_dsc_init(&d);
  d.bg_opa=LV_OPA_COVER;
  for (int r=0;r<nr;++r) for(int c=0;c<nc;++c) {
    const double z=mesh[nr-1-r][c];
    lv_area_t cell;
    cell.x1=area.x1+c*width/nc; cell.x2=area.x1+(c+1)*width/nc-2;
    cell.y1=area.y1+band+r*height/nr; cell.y2=area.y1+band+(r+1)*height/nr-2;
    if (cell.x2<cell.x1 || cell.y2<cell.y1) continue;
    auto weight=static_cast<uint8_t>(std::min(1.0,std::abs(z)/scale_mm)*255);
    d.bg_color=lv_color_mix(lv_color_hex(z<0?0x1858ae:0xb32c32),lv_color_hex(0x354653),weight);
    lv_draw_rect(ctx,&d,&cell);
    if (width/nc>=32 && height/nr>=14) {
      auto value=width/nc>=52 ? fmt::format("{:.3f}",z) : fmt::format("{:.2f}",z);
      text(cell,value.c_str(),width/nc>=60 && height/nr>=21?&lv_font_montserrat_14:&lv_font_montserrat_10,0xffffff);
    }
  }
}
