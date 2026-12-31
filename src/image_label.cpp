#include "image_label.h"
#include <cstring>
#include <cstdio>

// ImageLabel::ImageLabel(lv_obj_t *parent, const void *img, const char *value)
//   : ImageLabel(parent, img, v, 100)
// {
//   lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
//   lv_obj_set_size(cont, LV_PCT(45), LV_PCT(20));
//   lv_obj_set_style_border_width(cont, 2, 0);

//   lv_img_set_src(image, img);
//   lv_label_set_text(label, value);

//   lv_obj_align(image, LV_ALIGN_LEFT_MID, -30, 0);
//   lv_obj_align(label, LV_ALIGN_RIGHT_MID, 0, 0);
// }

ImageLabel::ImageLabel(lv_obj_t *parent,
		       const void* img,
		       int32_t width_pct,
		       int32_t height_pct,
		       const char *value)
  : cont(lv_obj_create(parent))
  , image(lv_img_create(cont))
  , label(lv_label_create(cont))
{
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(cont, LV_PCT(width_pct), LV_PCT(height_pct));
  lv_obj_set_style_border_width(cont, 1, 0);
  lv_obj_set_style_border_side(cont, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_color(cont, lv_color_hex(0x324a5e), 0);
  lv_obj_set_style_pad_left(cont, 5, 0);
  lv_obj_set_style_pad_right(cont, 5, 0);

  lv_img_set_src(image, img);
  lv_label_set_text(label, value);

  lv_obj_align(image, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_align(label, LV_ALIGN_RIGHT_MID, 0, 0);
}

ImageLabel::ImageLabel(lv_obj_t *parent,
		       const void* img,
		       uint16_t img_scale,
		       int32_t width_pct,
		       int32_t height_pct,
		       const char *v)
  : ImageLabel(parent, img, width_pct, height_pct, v)
{
  auto wscale = lv_disp_get_hor_res(NULL) / 800.0;
  lv_img_set_size_mode(image, LV_IMG_SIZE_MODE_REAL);
  lv_img_set_zoom(image, img_scale * wscale);
}

ImageLabel::ImageLabel(lv_obj_t *parent,
		       const void* img,
		       uint16_t img_scale,
		       const char *v)
  : ImageLabel(parent, img, img_scale, 45, 20, v)
{
}

ImageLabel::~ImageLabel() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
}

lv_obj_t *ImageLabel::get_container() {
  return cont;
}

void ImageLabel::update_label(const char *v) {
  if (std::strcmp(v, lv_label_get_text(label)) != 0) {
    lv_label_set_text(label, v);
  }
}

void ImageLabel::caption(const char *text, uint32_t color) {
  const bool small = lv_disp_get_hor_res(nullptr) <= 480;
  lv_obj_add_flag(image, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_pad_all(cont, 0, 0);
  lv_obj_set_style_pad_left(cont, small ? 3 : 8, 0);
  lv_obj_set_style_border_width(cont, small ? 2 : 3, 0);
  lv_obj_set_style_border_side(cont, LV_BORDER_SIDE_LEFT, 0);
  lv_obj_set_style_border_color(cont, lv_color_hex(color), 0);
  auto *title = lv_label_create(cont);
  lv_label_set_text(title, text);
  lv_obj_set_style_text_color(title, lv_color_hex(0xbacbd7), 0);
  lv_obj_set_style_text_font(title, small ? &lv_font_montserrat_10 : &lv_font_montserrat_14, 0);
  lv_obj_align(title, LV_ALIGN_LEFT_MID, 0, small ? -7 : -12);
  lv_obj_set_style_text_font(label, small ? &lv_font_montserrat_12 : &lv_font_montserrat_20, 0);
  lv_obj_set_width(label, LV_PCT(98));
  lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
  lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, small ? 7 : 10);
}

void ImageLabel::icon_row(const lv_img_dsc_t *src) {
  const bool small = lv_disp_get_hor_res(nullptr) <= 480;
  lv_obj_set_style_pad_all(cont, 0, 0);
  lv_obj_set_style_border_width(cont, 0, 0);
  lv_obj_set_style_pad_column(cont, small ? 2 : 5, 0);
  lv_obj_set_style_bg_opa(cont,LV_OPA_COVER,0);
  lv_obj_set_style_bg_color(cont,lv_color_hex(0x111619),0);
  lv_obj_set_style_radius(cont,small?4:8,0);
  lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  row_icon=std::make_unique<RowIcon>(*src);
  lv_img_set_zoom(image,256);
  lv_img_set_src(image,&row_icon->image);
  lv_img_set_size_mode(image,LV_IMG_SIZE_MODE_REAL);
  lv_obj_set_style_img_recolor(image, lv_color_white(), 0);
  lv_obj_set_style_img_recolor_opa(image, LV_OPA_COVER, 0);
  lv_obj_set_style_text_font(label, small ? &lv_font_montserrat_10 : &lv_font_montserrat_16, 0);
}
