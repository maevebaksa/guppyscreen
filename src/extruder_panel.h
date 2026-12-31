#ifndef __EXTRUDER_PANEL_H__
#define __EXTRUDER_PANEL_H__

#include "websocket_client.h"
#include "notify_consumer.h"
#include <functional>
#include "spoolman_panel.h"
#include "selector.h"
#include "button_container.h"
#include "sensor_container.h"
#include "numpad.h"
#include "lvgl/lvgl.h"

class ExtruderPanel : public NotifyConsumer {
 public:
  ExtruderPanel(KWebSocketClient &ws, std::mutex &l, Numpad &np, SpoolmanPanel &sm);
  ~ExtruderPanel();

  std::function<void()> open_pressure;
  void foreground();
  void hide();
  void enable_spoolman();  
  void consume(json &j);
  void handle_callback(lv_event_t *e);

  static void _handle_callback(lv_event_t *event) {
    ExtruderPanel *panel = (ExtruderPanel*)event->user_data;
    panel->handle_callback(event);
  };

 private:
  KWebSocketClient &ws;
  lv_obj_t *panel_cont;
  SpoolmanPanel &spoolman_panel;
  std::string active_tool{"extruder"};
  json readings;
  lv_obj_t *tool_card;
  lv_obj_t *tool_label;
  lv_obj_t *temperature_btn;
  lv_obj_t *preset_label;
  void presets(bool visible);
  Selector temp_selector;
  Selector length_selector;
  Selector speed_selector;
  ButtonContainer load_btn;
  ButtonContainer unload_btn;
  ButtonContainer pressure_btn;
  ButtonContainer cooldown_btn;
  ButtonContainer spoolman_btn;
  ButtonContainer extrude_btn;
  ButtonContainer retract_btn;
  std::string load_filament_macro;
  std::string unload_filament_macro;
  std::string cooldown_macro;
};

#endif // __EXTRUDER_PANEL_H__
