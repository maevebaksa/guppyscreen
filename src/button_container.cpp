#include "job_icons.h"
#include "button_container.h"
#include "panel_icons.h"
#include "ks_icons.h"
#include <cstring>

namespace {
// Shared action artwork for every secondary panel, including popups.
const lv_img_dsc_t *action_icon(const char *text) {
  static const struct { const char *name; const lv_img_dsc_t *icon; } icons[] = {
    {"Calibrate", &panel_icons::refresh},
    {"Add profile", &jobicons::increase}, {"Clear", &panel_icons::cancel},
    {"Fine Tuning", &ks::fine_tune}, {"Disable Motors", &panel_icons::motor_off},
    {"Home", &panel_icons::home},
    {"Heightmap", &panel_icons::bed_mesh},
    {"Save", &jobicons::sd},
    {"Save Profile", &panel_icons::load},
    {"Clear Profile", &panel_icons::cancel},
    {"Reset", &panel_icons::refresh},
    {"Reset Z", &panel_icons::refresh},
    {"Reset PA", &panel_icons::refresh},
    {"Speed Reset", &panel_icons::refresh},
    {"Flow Reset", &panel_icons::refresh},
    {"Reload", &panel_icons::refresh},
    {"Save/Restart", &panel_icons::refresh},
    {"PA+", &panel_icons::arrow_up},
    {"Speed +", &jobicons::speed_plus},
    {"Extrusion +", &jobicons::flow_plus},
    {"Max", &jobicons::fan_on},
    {"PA-", &panel_icons::arrow_down},
    {"Speed -", &jobicons::speed_minus},
    {"Extrusion -", &jobicons::flow_minus},
    {"Off", &panel_icons::cancel},
    {"TMC Metrics", &panel_icons::info},
    {"Input Shaper", &ks::fine_tune},
    {"Limits", &ks::fine_tune},
    {"TMC Autotune", &ks::fine_tune},
    {"Belts/Shake", &ks::move},
    {"Shake Belts", &ks::move},
    {"Excite", &ks::move},
    {"Power Devices", &ks::light},
    {"Home All", &panel_icons::home}, {"Home XY", &panel_icons::home},
    {"Y+", &panel_icons::arrow_up}, {"Y-", &panel_icons::arrow_down},
    {"X+", &panel_icons::arrow_right}, {"X-", &panel_icons::arrow_left},
    {"Z+", &panel_icons::z_closer}, {"Z-", &panel_icons::z_farther},
    {"Motor Off", &panel_icons::motor_off}, {"Back", &ks::back},
    {"Stop", &ks::emergency}, {"Cooldown", &ks::cool_down},
    {"Pressure Advance", &ks::settings}, {"Settings", &ks::settings}, {"Print", &ks::printer},
    {"Printers", &ks::printer}, {"Fine Tune", &ks::fine_tune},
    {"Load", &panel_icons::filament}, {"Unload", &panel_icons::retract},
    {"Extrude", &ks::extrude}, {"Retract", &panel_icons::retract},
    {"Spoolman", &panel_icons::spoolman}, {"Pause", &panel_icons::pause},
    {"Resume", &panel_icons::resume}, {"Cancel", &jobicons::stop},
    {"Status", &panel_icons::info}, {"System", &panel_icons::info},
    {"Bed Mesh", &panel_icons::bed_mesh}, {"Wi-Fi", &panel_icons::network},
    {"Restart Klipper", &panel_icons::refresh}, {"Restart\nFirmware", &panel_icons::refresh},
    {"Restart UI", &panel_icons::refresh}, {"Update UI", &panel_icons::load}
  };
  if (text) for (auto &entry : icons) if (!std::strcmp(text, entry.name)) return entry.icon;
  return nullptr;
}
}
#include "config.h"
#include "spdlog/spdlog.h"

ButtonContainer::ButtonContainer(lv_obj_t *parent,
				 const void *btn_img,
				 const char *text,
				 lv_event_cb_t cb,
				 void* user_data,
				 const std::string &prompt,
				 const std::function<void()> &pcb)
  : btn_cont(lv_obj_create(parent))
  , btn(lv_imgbtn_create(btn_cont))
  , label(lv_label_create(btn_cont))
  , prompt_text(prompt)
  , prompt_callback(pcb)
{
  auto *art = action_icon(text);
  if (art) {
    btn_img = art;
    bool stop = art == &ks::emergency;
    lv_obj_set_style_img_recolor(btn, stop ? lv_color_hex(0xff3838) : lv_color_white(), 0);
    lv_obj_set_style_img_recolor_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_img_recolor(btn, lv_color_hex(0x65717a), LV_STATE_DISABLED);
    lv_obj_set_style_img_recolor(btn, lv_color_white(), LV_STATE_PRESSED);
  }
  lv_obj_set_style_pad_all(btn_cont, 0, 0);
  lv_obj_set_style_pad_ver(btn_cont, 3, 0);
  lv_obj_set_style_bg_opa(btn_cont, LV_OPA_COVER, 0);
  static constexpr uint32_t colors[] = {0xed6500, 0xb10080, 0x009384, 0xa7e100};
  lv_obj_set_style_border_side(btn_cont, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_width(btn_cont, lv_disp_get_hor_res(nullptr) >= 700 ? 5 : 3, 0);
  lv_obj_set_style_border_color(btn_cont, lv_color_hex(colors[lv_obj_get_index(btn_cont) % 4]), 0);
  lv_obj_set_style_bg_color(btn_cont, lv_color_hex(0x324a5e), LV_STATE_PRESSED);
  auto width_scale = (double)lv_disp_get_hor_res(NULL) / 800.0;
  lv_obj_set_size(btn_cont, 150 * width_scale, LV_SIZE_CONTENT);

  lv_obj_clear_flag(btn_cont, LV_OBJ_FLAG_SCROLLABLE);
  // lv_obj_add_style(btn_cont, &style, LV_PART_MAIN);
  lv_imgbtn_set_src(btn, LV_IMGBTN_STATE_RELEASED, NULL, btn_img, NULL);
  lv_obj_set_width(btn, LV_SIZE_CONTENT);
  // lv_obj_align(btn, LV_ALIGN_CENTER, 0, 0);
  lv_obj_align(btn, LV_ALIGN_TOP_MID, 0, 0);

  lv_obj_add_flag(btn, LV_OBJ_FLAG_EVENT_BUBBLE);
  // lv_obj_add_flag(btn_cont, LV_OBJ_FLAG_EVENT_BUBBLE);

  Config *conf = Config::get_instance();
  auto estop = conf->get_json("/prompt_emergency_stop");
  auto prompt_estop = estop.is_null() ? false : estop.template get<bool>();

  if (cb != NULL && !pcb) {
    lv_obj_add_event_cb(btn_cont, &ButtonContainer::_handle_callback, LV_EVENT_PRESSED, this);
    lv_obj_add_event_cb(btn_cont, &ButtonContainer::_handle_callback, LV_EVENT_RELEASED, this);
    
    lv_obj_add_event_cb(btn_cont, cb, LV_EVENT_CLICKED, user_data);
  }
  else if (cb != NULL && pcb) {
    if (prompt_estop || art == &jobicons::stop) {
      lv_obj_add_event_cb(btn_cont, [](lv_event_t *e) {
	lv_event_code_t code = lv_event_get_code(e);
	if (code == LV_EVENT_CLICKED) {
	  ((ButtonContainer*)e->user_data)->handle_prompt();
	}
      }, LV_EVENT_CLICKED, this);
    } else {
      lv_obj_add_event_cb(btn_cont, &ButtonContainer::_handle_callback, LV_EVENT_PRESSED, this);
      lv_obj_add_event_cb(btn_cont, &ButtonContainer::_handle_callback, LV_EVENT_RELEASED, this);
    
      lv_obj_add_event_cb(btn_cont, cb, LV_EVENT_CLICKED, user_data);
    }
  }

  lv_label_set_text(label, text);
  lv_obj_set_width(label, LV_PCT(100));
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(label, lv_palette_darken(LV_PALETTE_GREY, 1), LV_STATE_DISABLED);

  lv_obj_set_flex_flow(btn_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(btn_cont, 3, 0);
  lv_obj_set_flex_align(btn_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  // lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, 5);
  // lv_obj_set_style_border_width(btn_cont, 2, 0);
}

ButtonContainer::~ButtonContainer() {
}

lv_obj_t *ButtonContainer::get_container() {
  return btn_cont;
}

lv_obj_t *ButtonContainer::get_button() {
  return btn;
}

void ButtonContainer::disable() {
  lv_obj_add_state(btn, LV_STATE_DISABLED);
  lv_obj_add_state(btn_cont, LV_STATE_DISABLED);
  lv_obj_add_state(label, LV_STATE_DISABLED);
  
}

void ButtonContainer::enable() {
  lv_obj_clear_state(btn, LV_STATE_DISABLED);
  lv_obj_clear_state(btn_cont, LV_STATE_DISABLED);
  lv_obj_clear_state(label, LV_STATE_DISABLED);
}

void ButtonContainer::hide() {
  lv_obj_add_flag(btn_cont, LV_OBJ_FLAG_HIDDEN);
}

void ButtonContainer::set_image(const void *img) {
  lv_imgbtn_set_src(btn, LV_IMGBTN_STATE_RELEASED, NULL, img, NULL);
}

void ButtonContainer::handle_callback(lv_event_t *e) {
  const lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSED) {
    lv_imgbtn_set_state(btn, LV_IMGBTN_STATE_PRESSED);
  } else if (code == LV_EVENT_RELEASED) {
    lv_imgbtn_set_state(btn, LV_IMGBTN_STATE_RELEASED);
  }
}

void ButtonContainer::handle_prompt() {
  static const char * btns[] = {"Confirm", "Cancel", ""};

  lv_obj_t *mbox1 = lv_msgbox_create(NULL, NULL, prompt_text.c_str(), btns, false);
  lv_obj_t *msg = ((lv_msgbox_t*)mbox1)->text;
  lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);  
  lv_obj_set_width(msg, LV_PCT(100));
  lv_obj_center(msg);
  
  lv_obj_t *btnm = lv_msgbox_get_btns(mbox1);
  lv_btnmatrix_set_btn_ctrl(btnm, 0, LV_BTNMATRIX_CTRL_CHECKED);
  lv_btnmatrix_set_btn_ctrl(btnm, 1, LV_BTNMATRIX_CTRL_CHECKED);
  lv_obj_add_flag(btnm, LV_OBJ_FLAG_FLOATING);
  lv_obj_align(btnm, LV_ALIGN_BOTTOM_MID, 0, 0);
  
  auto hscale = (double)lv_disp_get_ver_res(NULL) / 480.0;

  lv_obj_set_size(btnm, LV_PCT(90), 50 *hscale);
  lv_obj_set_size(mbox1, LV_PCT(50), LV_PCT(35));

  lv_obj_add_event_cb(mbox1, [](lv_event_t *e) {
    lv_obj_t *obj = lv_obj_get_parent(lv_event_get_target(e));
    uint32_t clicked_btn = lv_msgbox_get_active_btn(obj);
    if(clicked_btn == 0) {
      ((ButtonContainer*)e->user_data)->run_callback();
    }
    
    lv_msgbox_close(obj);

  }, LV_EVENT_VALUE_CHANGED, this);

  lv_obj_center(mbox1);
}

void ButtonContainer::run_callback() {
  prompt_callback();
}
