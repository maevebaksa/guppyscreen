#pragma once
#include "lvgl/lvgl.h"
#include <algorithm>
#include <vector>
#include <cstring>

// The dashboard owns the four navigation buttons. A secondary page leaves
// their screen area free and retains its original Back callback for cleanup.
namespace kspage {
struct Page { lv_obj_t *body, *frame, *back, *temperatures, *clock; };
inline std::vector<Page> stack;
inline lv_obj_t *summary = nullptr, *time_label = nullptr;
inline lv_obj_t *readout(lv_obj_t *parent,const lv_img_dsc_t *tool,const lv_img_dsc_t *second,const lv_img_dsc_t *bed) {
  auto *bar=lv_obj_create(parent);
  lv_obj_set_size(bar,LV_SIZE_CONTENT,lv_disp_get_ver_res(nullptr)/13);
  lv_obj_set_style_pad_all(bar,0,0);
  lv_obj_set_style_pad_column(bar,4,0);
  lv_obj_set_flex_flow(bar,LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(bar,LV_FLEX_ALIGN_START,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);
  lv_obj_clear_flag(bar,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
  for (auto *src : {tool,second,bed}) {
    auto *icon=lv_img_create(bar);
    lv_img_set_src(icon,src);
    lv_obj_set_style_img_recolor(icon,lv_color_white(),0);
    lv_obj_set_style_img_recolor_opa(icon,LV_OPA_COVER,0);
    auto *value=lv_label_create(bar);
    lv_label_set_text(value,"");
    lv_obj_add_flag(icon,LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(value,LV_OBJ_FLAG_HIDDEN);
  }
  return bar;
}
inline void reading(lv_obj_t *bar,int i,const char *value) {
  auto *icon=lv_obj_get_child(bar,2*i), *label=lv_obj_get_child(bar,2*i+1);
  if(std::strcmp(lv_label_get_text(label),value)==0) return;
  lv_label_set_text(label,value);
  for(auto *obj : {icon,label}) {
    if(*value) lv_obj_clear_flag(obj,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(obj,LV_OBJ_FLAG_HIDDEN);
  }
}
inline void tick() {
  if (stack.empty() || !summary || !time_label) return;
  auto &p = stack.back();
  for(int i=0;i<3;++i) reading(p.temperatures,i,lv_label_get_text(lv_obj_get_child(summary,2*i+1)));
  lv_label_set_text(p.clock, lv_label_get_text(time_label));
}
inline void close(lv_obj_t *body) {
  auto it = std::find_if(stack.begin(), stack.end(), [body](const Page &p){ return p.body == body; });
  if (it == stack.end()) { lv_obj_move_background(body); return; }
  auto *frame = it->frame;
  stack.erase(it);
  lv_obj_add_flag(frame, LV_OBJ_FLAG_HIDDEN);
  tick();
}
inline bool back() {
  if (stack.empty()) return false;
  Page top = stack.back();
  lv_event_send(top.back, LV_EVENT_CLICKED, nullptr);
  if (!stack.empty() && stack.back().body == top.body) close(top.body);
  return true;
}
inline void set_title(lv_obj_t *body,const char *title) {
  auto *frame=lv_obj_get_parent(body);
  if (frame!=lv_scr_act()) lv_label_set_text(lv_obj_get_child(frame,2),title);
}
inline void open(lv_obj_t *body, lv_obj_t *back_button, const char *title) {
  auto *frame = lv_obj_get_parent(body);
  if (frame == lv_scr_act()) {
    const int w = lv_disp_get_hor_res(nullptr), h = lv_disp_get_ver_res(nullptr);
    frame = lv_obj_create(lv_scr_act());
    lv_obj_set_size(frame, w-w/10, h);
    lv_obj_align(frame, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_obj_set_style_pad_all(frame, 0, 0);
    lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
    lv_obj_clear_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
    auto src=[](int i){return static_cast<const lv_img_dsc_t*>(lv_img_get_src(lv_obj_get_child(summary,i)));};
    auto *readings=readout(frame,src(0),src(2),src(4));
    auto *clock = lv_label_create(frame);
    auto *heading = lv_label_create(frame);
    lv_obj_align(readings, LV_ALIGN_TOP_LEFT, 6, 0);
    lv_obj_align(clock, LV_ALIGN_TOP_RIGHT, -6, 8);
    lv_label_set_text(heading, title);
    lv_obj_set_width(heading, LV_PCT(41));
    lv_label_set_long_mode(heading, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, w/10, 8);
    lv_obj_set_parent(body, frame);
    lv_obj_set_size(body, LV_PCT(100), h-h/13);
    lv_obj_align(body, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_flag(back_button, LV_OBJ_FLAG_HIDDEN);
  }
  set_title(body,title);
  stack.erase(std::remove_if(stack.begin(), stack.end(), [body](const Page &p){return p.body==body;}),stack.end());
  stack.push_back({body,frame,back_button,lv_obj_get_child(frame,0),lv_obj_get_child(frame,1)});
  tick();
  lv_obj_clear_flag(frame, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(frame);
}
inline void rule(lv_obj_t *obj, uint32_t color = 0x324a5e) {
  lv_obj_set_style_radius(obj, 0, 0);
  lv_obj_set_style_border_side(obj, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_width(obj, 1, 0);
  lv_obj_set_style_border_color(obj, lv_color_hex(color), 0);
}
inline void clear_empty(lv_obj_t *parent) {
  auto *last = lv_obj_get_child(parent, -1);
  if (last && lv_obj_check_type(last, &lv_label_class)) lv_obj_del(last);
}
inline void empty(lv_obj_t *parent, const char *message) {
  auto *label = lv_label_create(parent);
  lv_label_set_text(label, message);
  lv_obj_set_style_text_color(label, lv_color_hex(0xbacbd7), 0);
  lv_obj_add_flag(label, LV_OBJ_FLAG_FLOATING);
  lv_obj_center(label);
}
}
