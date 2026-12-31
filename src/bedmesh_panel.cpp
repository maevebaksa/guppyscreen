#include "job_icons.h"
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
  , controls_cont(lv_obj_create(cont))
  , save_btn(controls_cont, &sd_img, "Add profile", &BedMeshPanel::_handle_callback, this)
  , clear_btn(controls_cont, &delete_img, "Clear", &BedMeshPanel::_handle_callback, this)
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
  lv_obj_set_size(mesh_table, LV_PCT(49), LV_PCT(100));
  lv_obj_set_style_pad_all(mesh_table, 0, 0);
  lv_obj_clear_flag(mesh_table, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(mesh_table, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_add_event_cb(mesh_table, &BedMeshPanel::_mesh_draw_cb, LV_EVENT_DRAW_MAIN, this);
  lv_obj_set_size(profile_cont, LV_PCT(49), LV_PCT(100));
  lv_obj_align(profile_cont, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_set_style_pad_all(profile_cont, 0, 0);
  lv_obj_set_style_pad_row(profile_cont, 5, 0);
  lv_obj_set_flex_flow(profile_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(profile_cont,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);
  lv_obj_add_event_cb(mesh_table, [](lv_event_t *e) {
    auto *p=static_cast<BedMeshPanel*>(e->user_data);
    if (p->details.empty()) return;
    static const char *ok[]={"Close",""};
    auto *box=lv_msgbox_create(nullptr,"Bed Mesh",p->details.c_str(),ok,false);
    lv_obj_add_event_cb(box,[](lv_event_t *ev){lv_msgbox_close(lv_event_get_current_target(ev));},LV_EVENT_VALUE_CHANGED,nullptr);
    lv_obj_center(box);
  }, LV_EVENT_CLICKED, this);
  lv_obj_move_to_index(controls_cont,0);
  lv_obj_set_size(controls_cont,LV_PCT(100),h/6);
  lv_obj_set_style_pad_all(controls_cont, 3, 0);
  lv_obj_set_style_pad_column(controls_cont, 6, 0);
  lv_obj_set_flex_flow(controls_cont, LV_FLEX_FLOW_ROW);
  lv_obj_clear_flag(controls_cont, LV_OBJ_FLAG_SCROLLABLE);
  for (auto *b : {&save_btn,&clear_btn,&calibrate_btn}) {
    auto *label=lv_obj_get_child(b->get_container(),1);
    lv_obj_set_width(label,LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(b->get_container(),LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(b->get_container(),small?3:9,0);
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

  profile_row("",true);
  ws.register_notify_update(this);
}

BedMeshPanel::~BedMeshPanel() {
  ws.unregister_notify_update(this);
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
    details.clear();
    auto bounds = [&](const char *key,double &x,double &y) {
      auto a=field(key);
      x=y=0;
      if (a.is_array() && a.size()>=2 && a[0].is_number() && a[1].is_number()) {
        x=a[0].get<double>(); y=a[1].get<double>();
      }
    };
    bounds("mesh_min",xmin,ymin);
    bounds("mesh_max",xmax,ymax);
    if (!mesh.empty()) {
      save_btn.enable();
      double low=mesh.front().front(),high=low;
      for (auto &row:mesh) for(double z:row) { low=std::min(low,z); high=std::max(high,z); }
      details=fmt::format("{}\n{} x {}   Range {:.3f} mm\nLow {:.3f}   High {:.3f}",active_profile.empty()?"Unsaved mesh":active_profile,columns,mesh.size(),high-low,low,high);
      refresh_profile_info(active_profile);
    } else save_btn.disable();
    lv_obj_invalidate(mesh_table);
    lv_obj_clean(profile_cont);
    profile_row("",mesh.empty());
    auto profiles=field("profiles");
    if (profiles.is_object()) {
      if (profiles.contains("default")) profile_row("default",active_profile=="default");
      for(auto &el:profiles.items()) if(el.key()!="default") profile_row(el.key(),el.key()==active_profile);
    }
    lv_obj_set_flex_align(profile_cont,(profiles.size()+1)*lv_disp_get_ver_res(nullptr)/6 > lv_disp_get_ver_res(nullptr)*7/10 ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);
  }
}

void BedMeshPanel::refresh_profile_info(std::string profile) {
  auto &profiles=State::get_instance()->get_data("/printer_state/bed_mesh/profiles"_json_pointer);
  if (!profiles.contains(profile) || !profiles.at(profile).contains("mesh_params")) return;
  const auto &p=profiles.at(profile).at("mesh_params");
  if (p.contains("algo") && p.at("algo").is_string()) details+="\n"+p.at("algo").get<std::string>();
  if (p.contains("tension") && p.at("tension").is_number()) details+=fmt::format("   Tension {:.2f}",p.at("tension").get<double>());
  auto axis=[&](const char *k,double &x){if(p.contains(k)&&p.at(k).is_number()) x=p.at(k).get<double>();};
  if(xmin==xmax){axis("min_x",xmin);axis("max_x",xmax);}
  if(ymin==ymax){axis("min_y",ymin);axis("max_y",ymax);}
}

void BedMeshPanel::profile_row(const std::string &name,bool active) {
  auto *row=lv_obj_create(profile_cont);
  const int h=lv_disp_get_ver_res(nullptr);
  lv_obj_set_size(row,LV_PCT(100),h/7);
  lv_obj_set_style_pad_all(row,2,0);
  lv_obj_set_flex_flow(row,LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row,LV_FLEX_ALIGN_START,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);
  lv_obj_clear_flag(row,LV_OBJ_FLAG_SCROLLABLE);
  auto *radio=lv_btn_create(row);
  lv_obj_set_size(radio,1,LV_PCT(100));
  lv_obj_set_flex_grow(radio,1);
  lv_obj_set_style_pad_all(radio,0,0);
  lv_obj_set_style_border_width(radio,0,0);
  lv_obj_add_event_cb(radio,_handle_profile_action,LV_EVENT_CLICKED,this);
  auto *dot=lv_obj_create(radio);
  lv_obj_set_size(dot,h/23,h/23);
  lv_obj_set_style_radius(dot,LV_RADIUS_CIRCLE,0);
  lv_obj_set_style_border_width(dot,active?4:1,0);
  lv_obj_set_style_border_color(dot,lv_color_hex(active?0x3584e4:0xcccccc),0);
  lv_obj_set_style_bg_color(dot,lv_color_hex(active?0xffffff:0x324a5e),0);
  lv_obj_set_style_bg_opa(dot,LV_OPA_COVER,0);
  lv_obj_clear_flag(dot,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(dot,LV_ALIGN_LEFT_MID,2,0);
  auto *label=lv_label_create(radio);
  lv_label_set_text(label,name.empty()?"None":name.c_str());
  lv_label_set_long_mode(label,LV_LABEL_LONG_CLIP);
  lv_obj_set_width(label,LV_PCT(78));
  lv_obj_set_style_text_font(label,h<400?&lv_font_montserrat_12:&lv_font_montserrat_20,0);
  lv_obj_align(label,LV_ALIGN_LEFT_MID,h/15,0);
  if(name.empty()) return;
  for(int i=0;i<2;++i) {
    auto *button=lv_btn_create(row);
    lv_obj_set_size(button,h/7,LV_PCT(100));
    lv_obj_set_style_pad_all(button,0,0);
    lv_obj_set_style_border_color(button,lv_color_hex(i?0xb10080:0xa7e100),0);
    lv_obj_set_style_border_side(button,LV_BORDER_SIDE_BOTTOM,0);
    lv_obj_set_style_border_width(button,4,0);
    if(!i && name=="default") lv_obj_add_flag(button,LV_OBJ_FLAG_HIDDEN);
    if(!i && mesh.empty()) lv_obj_add_state(button,LV_STATE_DISABLED);
    if(!i) {
      auto *icon=lv_img_create(button);
      lv_img_set_src(icon,&jobicons::sd);
      lv_obj_set_style_img_recolor(icon,lv_color_white(),0);
      lv_obj_set_style_img_recolor_opa(icon,LV_OPA_COVER,0);
      lv_obj_center(icon);
    } else {
      auto *icon=lv_label_create(button);
      lv_label_set_text(icon,LV_SYMBOL_TRASH);
      lv_obj_center(icon);
    }
    lv_obj_add_event_cb(button,_handle_profile_action,LV_EVENT_CLICKED,this);
  }
}

void BedMeshPanel::foreground() {
  auto bm = State::get_instance()->get_data("/printer_state/bed_mesh"_json_pointer);
  spdlog::trace("bm {}", bm.dump());
  refresh_views(bm);
  
  kspage::open(cont, back_btn.get_container(), "Bed Mesh");
}

void BedMeshPanel::handle_callback(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);
  if (btn == save_btn.get_container()) {
    spdlog::trace("mesh save pressed");
    lv_obj_clear_flag(prompt, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN);

    lv_textarea_set_text(input, "");
    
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
  auto *button=lv_event_get_current_target(e);
  auto *row=lv_obj_get_parent(button);
  const std::string name=lv_label_get_text(lv_obj_get_child(lv_obj_get_child(row,0),1));
  if (lv_obj_get_index(row)==0) {
    if (!mesh.empty()) ws.gcode_script("BED_MESH_CLEAR");
    return;
  }
  if(name.find_first_of("\r\n\\\"")!=std::string::npos) return;
  switch(lv_obj_get_index(button)) {
    case 0:
      if (active_profile!=name) ws.gcode_script(fmt::format("BED_MESH_PROFILE LOAD=\"{}\"",name));
      break;
    case 1:
      lv_textarea_set_text(input,name.c_str());
      lv_obj_clear_flag(prompt,LV_OBJ_FLAG_HIDDEN);
      lv_obj_clear_flag(kb,LV_OBJ_FLAG_HIDDEN);
      lv_obj_move_foreground(prompt);
      break;
    case 2: {
      static const char *buttons[]={"Delete","Cancel",""};
      auto *box=lv_msgbox_create(nullptr,"Delete profile?",fmt::format("{}\nThis restarts the printer.",name).c_str(),buttons,false);
      auto *saved=lv_label_create(box);
      lv_label_set_text(saved,name.c_str());
      lv_obj_add_flag(saved,LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_event_cb(box,[](lv_event_t *event){
        auto *obj=lv_event_get_current_target(event);
        auto *panel=static_cast<BedMeshPanel*>(event->user_data);
        if(lv_msgbox_get_active_btn(obj)==0)
          panel->ws.gcode_script(fmt::format("BED_MESH_PROFILE REMOVE=\"{}\"\nSAVE_CONFIG",lv_label_get_text(lv_obj_get_child(obj,-1))));
        lv_msgbox_close(obj);
      },LV_EVENT_VALUE_CHANGED,this);
      lv_obj_center(box);
      break;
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
  const int left=width<260?25:39, bottom=height<230?20:32;
  auto text = [&](lv_area_t a, const char *str, const lv_font_t *font, uint32_t color) {
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.align=LV_TEXT_ALIGN_CENTER; d.color=lv_color_hex(color); d.font=font;
    a.y1 += (lv_area_get_height(&a)-lv_font_get_line_height(font))/2;
    lv_draw_label(ctx,&d,&a,str,nullptr);
  };
  if(mesh.empty()){text(area,"No mesh has been loaded",&lv_font_montserrat_14,0x808080);return;}
  const auto *font=width<260?&lv_font_montserrat_10:&lv_font_montserrat_16;
  height-=bottom; width-=left;
  auto axis=[&](int x,int y,int w,int h,const std::string &str) {
    auto a=area;
    a.x1+=x; a.y1+=y; a.x2=a.x1+w-1; a.y2=a.y1+h-1;
    text(a,str.c_str(),font,0x808080);
  };
  axis(0,height/2-bottom/2,left,bottom,"Y");
  axis(left+width/2-left/2,height,left,bottom,"X");
  if(ymin!=ymax) {
    axis(0,0,left,bottom,fmt::format("{:.0f}",ymax));
    axis(0,height-bottom,left,bottom,fmt::format("{:.0f}",ymin));
  }
  if(xmin!=xmax) {
    axis(left,height,left,bottom,fmt::format("{:.0f}",xmin));
    axis(width,height,left,bottom,fmt::format("{:.0f}",xmax));
  }
  area.x1+=left;
  const int nr=mesh.size(),nc=mesh.front().size();
  lv_draw_rect_dsc_t d;
  lv_draw_rect_dsc_init(&d);
  d.bg_opa=LV_OPA_COVER;
  for (int r=0;r<nr;++r) for(int c=0;c<nc;++c) {
    const double z=mesh[nr-1-r][c];
    lv_area_t cell;
    cell.x1=area.x1+c*width/nc; cell.x2=area.x1+(c+1)*width/nc-1;
    cell.y1=area.y1+r*height/nr; cell.y2=area.y1+(r+1)*height/nr-1;
    if (cell.x2<cell.x1 || cell.y2<cell.y1) continue;
    auto weight=static_cast<uint8_t>(std::min(1.0,std::abs(z)/0.25)*255);
    d.bg_color=lv_color_mix(lv_color_hex(z<0?0x0000ff:0xff0000),lv_color_white(),weight);
    lv_draw_rect(ctx,&d,&cell);
    if (width/nc>=32 && height/nr>=14) {
      auto value=fmt::format("{:.2f}",std::abs(z)<0.005?0.0:z);
      text(cell,value.c_str(),width/nc>=44 && height/nr>=21?&lv_font_montserrat_14:&lv_font_montserrat_10,0x000000);
    }
  }
}
