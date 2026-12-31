#ifndef __IMAGE_LABEL_H__
#define __IMAGE_LABEL_H__

#include "lvgl/lvgl.h"
#include "job_icons.h"
#include <memory>

class ImageLabel {
 public:
  ImageLabel(lv_obj_t *parent,
	     const void* img,
	     int32_t width_pct,
	     int32_t height_pct,
	     const char *v);
  ImageLabel(lv_obj_t *parent,
	     const void* img,
	     uint16_t img_scale,
	     int32_t width_pct,
	     int32_t height_pct,
	     const char *v);
  ImageLabel(lv_obj_t *parent,
	     const void* img,
	     uint16_t img_scale,
	     const char *v);
   
  
  ~ImageLabel();

  lv_obj_t *get_container();
  void icon_row(const lv_img_dsc_t *src);
  void caption(const char *text, uint32_t color);
  void update_label(const char* value);

 private:
  lv_obj_t *cont;
#ifdef GUPPY_SMALL_SCREEN
  using RowIcon=jobicons::Mask<17>;
#else
  using RowIcon=jobicons::Mask<27>;
#endif
  std::unique_ptr<RowIcon> row_icon;
  lv_obj_t *image;
  lv_obj_t *label;
  
};

#endif // __IMAGE_LABEL_H__
