#include "ks_page.h"
#include "ks_icons.h"
#include "config.h"
#include "main_panel.h"
#include "state.h"
#include "lvgl/lvgl.h"
#include "spdlog/spdlog.h"

#include <string>

LV_IMG_DECLARE(filament_img);
LV_IMG_DECLARE(light_img);
LV_IMG_DECLARE(move);
LV_IMG_DECLARE(print);
LV_IMG_DECLARE(extruder);
LV_IMG_DECLARE(bed);
LV_IMG_DECLARE(fan);
LV_IMG_DECLARE(heater);

LV_FONT_DECLARE(materialdesign_font_40);
#define MACROS_SYMBOL "\xF3\xB1\xB2\x83"
#define CONSOLE_SYMBOL "\xF3\xB0\x86\x8D"
#define TUNE_SYMBOL "\xF3\xB1\x95\x82"
#define HOME_SYMBOL "\xF3\xB0\x8B\x9C"
#define SETTING_SYMBOL "\xF3\xB0\x92\x93"

MainPanel::MainPanel(KWebSocketClient &websocket,
		     std::mutex &lock,
		     SpoolmanPanel &sm)
  : NotifyConsumer(lock)
  , ws(websocket)
  , homing_panel(ws, lock)
  , fan_panel(ws, lock)
  , led_panel(ws, lock)    
  , tabview(lv_tabview_create(lv_scr_act(), LV_DIR_LEFT, lv_disp_get_hor_res(nullptr)/10))
  , main_tab(lv_tabview_add_tab(tabview, HOME_SYMBOL))
  , macros_tab(lv_tabview_add_tab(tabview, MACROS_SYMBOL))
  , macros_panel(ws, lock, macros_tab)
  , console_tab(lv_tabview_add_tab(tabview, CONSOLE_SYMBOL))
  , console_panel(ws, lock, console_tab)
  , printertune_tab(lv_tabview_add_tab(tabview, TUNE_SYMBOL))
  , setting_tab(lv_tabview_add_tab(tabview, SETTING_SYMBOL))
  , setting_panel(websocket, lock, setting_tab, sm)
  , main_cont(lv_obj_create(main_tab))
  , print_status_panel(websocket, lock, main_cont)
  , print_panel(ws, lock, print_status_panel)
  , printertune_panel(ws, lock, printertune_tab, print_status_panel.get_finetune_panel())
  , numpad(Numpad(main_cont))
  , extruder_panel(ws, lock, numpad, sm)
  , prompt_panel(websocket, lock, main_cont)
  , spoolman_panel(sm)
  , temp_cont(lv_obj_create(main_cont))
  , temp_chart(lv_chart_create(main_cont))
{
    lv_style_init(&style);
    lv_style_set_img_recolor_opa(&style, LV_OPA_30);
    lv_style_set_img_recolor(&style, lv_color_black());
    lv_style_set_border_width(&style, 0);
    lv_style_set_bg_color(&style, lv_palette_darken(LV_PALETTE_GREY, 4));

    ws.register_notify_update(this);    
}

MainPanel::~MainPanel() {
  if (clock_timer) lv_timer_del(clock_timer);
  sensors.clear();
  if (tabview != NULL) {
    lv_obj_del(tabview);
    tabview = NULL;
  }
}

void MainPanel::subscribe() {
  spdlog::trace("main panel subscribing");
  ws.send_jsonrpc("printer.gcode.help", [this](json &d) { console_panel.handle_macros(d); });
  print_panel.subscribe();
}

PrinterTunePanel& MainPanel::get_tune_panel() {
  return printertune_panel;
}

void MainPanel::init(json &j) {
  json initial = {{"params", json::array({j["/result/status"_json_pointer]})}};
  extruder_panel.consume(initial);
  std::lock_guard<std::mutex> lock(lv_lock);
  for (const auto &el : sensors) {
    auto target_value = j[json::json_pointer(fmt::format("/result/status/{}/target", el.first))];
    if (!target_value.is_null()) {
      int target = target_value.template get<int>();
      el.second->update_target(target);
    }

    auto temp_value = j[json::json_pointer(fmt::format("/result/status/{}/temperature", el.first))];
    if (!temp_value.is_null()) {
      int value = temp_value.template get<int>();
      el.second->update_value(value);
    }
  }

  refresh_header();
  macros_panel.populate();

  auto fans = State::get_instance()->get_display_fans();
  print_status_panel.init(fans);
  printertune_panel.init(j);
  ws.send_jsonrpc("server.temperature_store", [this](json &reply) {
    std::lock_guard<std::mutex> guard(lv_lock);
    const auto &store = reply["result"];
    if (!store.is_object()) return;
    for (const auto &entry : sensors) {
      auto sensor = store.find(entry.first);
      if (sensor != store.end() && sensor->contains("temperatures"))
        entry.second->load_history(sensor->at("temperatures"));
    }
  });
}

void MainPanel::consume(json &j) {  
  std::lock_guard<std::mutex> lock(lv_lock);
  for (const auto &el : sensors) {
    auto target_value = j[json::json_pointer(fmt::format("/params/0/{}/target", el.first))];
    if (!target_value.is_null()) {
      int target = target_value.template get<int>();
      el.second->update_target(target);
    }

    auto temp_value = j[json::json_pointer(fmt::format("/params/0/{}/temperature", el.first))];
    if (!temp_value.is_null()) {
      int value = temp_value.template get<int>();
      el.second->update_value(value);
    }
  }
  refresh_header();
}

static void scroll_begin_event(lv_event_t * e)
{
  /*Disable the scroll animations. Triggered when a tab button is clicked */
  if (lv_event_get_code(e) == LV_EVENT_SCROLL_BEGIN) {
    lv_anim_t * a = (lv_anim_t*)lv_event_get_param(e);
    if(a)  a->time = 0;
  }
}

void MainPanel::create_panel() {
  lv_obj_clear_flag(lv_tabview_get_content(tabview), LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(lv_tabview_get_content(tabview), scroll_begin_event, LV_EVENT_SCROLL_BEGIN, NULL);
  
  lv_obj_t * tab_btns = lv_tabview_get_tab_btns(tabview);
  lv_obj_set_style_bg_color(tab_btns, lv_palette_main(LV_PALETTE_GREY), LV_STATE_CHECKED | LV_PART_ITEMS);
  lv_obj_set_style_outline_width(tab_btns, 0, LV_PART_ITEMS | LV_STATE_FOCUS_KEY | LV_STATE_FOCUS_KEY);
  lv_obj_set_style_border_side(tab_btns, 0, LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_set_style_text_font(tab_btns, &materialdesign_font_40, LV_STATE_DEFAULT);

  // lv_obj_set_style_text_font(lv_scr_act(), LV_FONT_DEFAULT, 0);

  lv_obj_set_style_pad_all(main_tab, 0, 0);
  lv_obj_set_style_pad_all(macros_tab, 0, 0);
  lv_obj_set_style_pad_all(console_tab, 0, 0);
  lv_obj_set_style_pad_all(printertune_tab, 0, 0);
  lv_obj_set_style_pad_all(setting_tab, 0, 0);

  create_main(main_tab);
  const int bar_h=lv_disp_get_ver_res(nullptr)/13;
  const char *titles[]={"Macros","Console","Tune","Settings"};
  int i=0;
  for (auto *tab : {macros_tab,console_tab,printertune_tab,setting_tab}) {
    lv_obj_set_style_pad_top(tab,bar_h,0);
    auto *bar=lv_obj_create(tab);
    lv_obj_add_flag(bar,LV_OBJ_FLAG_FLOATING);
    lv_obj_clear_flag(bar,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(bar,LV_PCT(100),bar_h);
    lv_obj_set_style_pad_all(bar,0,0);
    lv_obj_align(bar,LV_ALIGN_TOP_LEFT,0,-bar_h);
    tab_readings[i]=kspage::readout(bar,&ks::extruder,&ks::extruder_1,&ks::bed);
    lv_obj_align(tab_readings[i],LV_ALIGN_LEFT_MID,6,0);
    auto *heading=lv_label_create(bar);
    lv_label_set_text(heading,titles[i]);
    lv_obj_align(heading,LV_ALIGN_CENTER,lv_disp_get_hor_res(nullptr)/10,0);
    tab_clocks[i]=lv_label_create(bar);
    lv_label_set_text(tab_clocks[i],"");
    lv_obj_align(tab_clocks[i],LV_ALIGN_RIGHT_MID,-6,0);
    ++i;
  }
  extruder_panel.open_pressure = [this]() {
    print_status_panel.get_finetune_panel().foreground(true);
  };
  print_status_panel.open_fans = [this]() { fan_panel.foreground(); };
  print_status_panel.open_settings = [this]() {
    while (kspage::back()) {}
    navigate(Settings);
  };
  
}

void MainPanel::handle_homing_cb(lv_event_t *event) {
  spdlog::trace("clicked homing1");
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    spdlog::trace("clicked homing");
    homing_panel.foreground();
  }
}

void MainPanel::handle_extrude_cb(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    spdlog::trace("clicked extruder");
    extruder_panel.foreground();
  }
}

void MainPanel::handle_fanpanel_cb(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    spdlog::trace("clicked fan panel");
    fan_panel.foreground();
  }
}

void MainPanel::handle_ledpanel_cb(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    spdlog::trace("clicked led panel");
    led_panel.foreground();
  }
}

void MainPanel::handle_print_cb(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    spdlog::trace("clicked print");
    print_panel.foreground();
  }
}

namespace {
constexpr uint32_t bg = 0x13181c;
constexpr uint32_t accent[] = {0xed6500, 0xb10080, 0x009384, 0xa7e100};
void flat(lv_obj_t *obj) {
  lv_obj_set_style_pad_all(obj, 0, 0);
  lv_obj_set_style_bg_color(obj, lv_color_hex(bg), 0);
  lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
  lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
}
}

lv_obj_t *MainPanel::tile(lv_obj_t *parent, Action action, const lv_img_dsc_t *icon,
                          const char *text, int col, int row, int span) {
  auto *box = lv_obj_create(parent);
  flat(box);
  lv_obj_set_style_bg_color(box, lv_color_hex(0x324a5e), LV_STATE_PRESSED);
  lv_obj_set_grid_cell(box, LV_GRID_ALIGN_STRETCH, col, span, LV_GRID_ALIGN_STRETCH, row, 1);
  auto *image = lv_img_create(box);
  int height = lv_disp_get_ver_res(nullptr);
  lv_img_set_src(image, icon);
  lv_img_set_size_mode(image, LV_IMG_SIZE_MODE_REAL);
  lv_obj_set_style_img_recolor(image, action == Emergency ? lv_color_hex(0xff0000) : lv_color_white(), 0);
  lv_obj_set_style_img_recolor_opa(image, LV_OPA_COVER, 0);
  lv_obj_align(image, LV_ALIGN_CENTER, 0, text ? -height/30 : 0);
  if (text) {
    lv_obj_set_style_border_side(box, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(box, std::max(3,height/72), 0);
    lv_obj_set_style_border_color(box, lv_color_hex(accent[(2*row + col) % 4]), 0);
    auto *label = lv_label_create(box);
    lv_obj_set_style_text_font(label, height >= 450 ? &lv_font_montserrat_20 : &lv_font_montserrat_14, 0);
    lv_label_set_text(label, text);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, height/16);
  }
  lv_obj_set_user_data(box, reinterpret_cast<void*>(uintptr_t(action)));
  lv_obj_add_event_cb(box, [](lv_event_t *e) {
    auto id = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(lv_event_get_current_target(e)));
    static_cast<MainPanel*>(e->user_data)->navigate(static_cast<Action>(id));
  }, LV_EVENT_CLICKED, this);
  return box;
}

void MainPanel::refresh_tab_bar() {
  int i=lv_tabview_get_tab_act(tabview);
  if(i<1 || i>4 || !tab_clocks[i-1]) return;
  for(int n=0;n<3;++n) kspage::reading(tab_readings[i-1],n,lv_label_get_text(lv_obj_get_child(summary,n*2+1)));
  lv_label_set_text(tab_clocks[i-1],lv_label_get_text(clock_label));
}

void MainPanel::navigate(Action action) {
  if (action == Emergency) {
    auto &prompt = Config::get_instance()->get_json("/prompt_emergency_stop");
    if (prompt == false) { ws.send_jsonrpc("printer.emergency_stop"); return; }
    static const char *buttons[] = {"Stop", "Cancel", ""};
    auto *box = lv_msgbox_create(nullptr, nullptr, "Emergency stop?", buttons, false);
    lv_obj_add_event_cb(box, [](lv_event_t *e) {
      auto *msg = lv_event_get_current_target(e);
      if (lv_msgbox_get_active_btn(msg) == 0)
        static_cast<MainPanel*>(e->user_data)->ws.send_jsonrpc("printer.emergency_stop");
      lv_msgbox_close(msg);
    }, LV_EVENT_VALUE_CHANGED, this);
    lv_obj_center(box);
    return;
  }
  if (action == Back && kspage::back()) return;
  if (action == Home || action == Macros) while (kspage::back()) {}
  numpad.hide();
  extruder_panel.hide();
  if (action == Home || action == More || action == Temperature || action == Back) {
    auto printer = Config::get_instance()->get_json("/default_printer");
    std::string heading = printer.is_string() ? printer.get<std::string>() : "Printer";
    if (action == More || (action == Back && lv_tabview_get_tab_act(tabview))) heading = "More";
    if (action == Temperature) heading = "Temperature";
    lv_label_set_text(title, heading.c_str());
  }
  switch (action) {
    case Move: homing_panel.foreground(); return;
    case Extrude:
      lv_label_set_text(title, "Extrude");
      extruder_panel.foreground();
      return;
    case Print: print_panel.foreground(); return;
    case Fans: fan_panel.foreground(); return;
    case Led: led_panel.foreground(); return;
    case Cooldown: ws.gcode_script("TURN_OFF_HEATERS"); return;
    case Macros: lv_tabview_set_act(tabview, 1, LV_ANIM_OFF); refresh_tab_bar(); return;
    case Console: lv_tabview_set_act(tabview, 2, LV_ANIM_OFF); refresh_tab_bar(); return;
    case Tune: lv_tabview_set_act(tabview, 3, LV_ANIM_OFF); refresh_tab_bar(); return;
    case Settings: lv_tabview_set_act(tabview, 4, LV_ANIM_OFF); refresh_tab_bar(); return;
    case Back: if (lv_tabview_get_tab_act(tabview)) {
      lv_tabview_set_act(tabview, 0, LV_ANIM_OFF); return;
    } break;
    default: break;
  }
  lv_tabview_set_act(tabview, 0, LV_ANIM_OFF);
  for (auto *group : {menu, more, temperature}) lv_obj_add_flag(group, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(action == More ? more : action == Temperature ? temperature : menu,
                    LV_OBJ_FLAG_HIDDEN);
}

void MainPanel::refresh_header() {
  std::string values[3];
  for (const auto &s:sensors) {
    int i=s.first=="extruder"?0:s.first=="extruder1"?1:s.first=="heater_bed"?2:-1;
    if(i>=0 && s.second->reading()!=-999) values[i]=fmt::format("{}°",s.second->reading());
  }
  for(int i=0;i<3;++i) kspage::reading(summary,i,values[i].c_str());
}

void MainPanel::create_main(lv_obj_t *parent) {
  const int width = lv_disp_get_hor_res(nullptr), h = lv_disp_get_ver_res(nullptr);
  const int railw = width / 10, w = width - railw;
  // Keep the native tabview pages. Cover only its button matrix with the action bar.
  auto *rail = lv_obj_create(tabview);
  flat(rail);
  lv_obj_add_flag(rail, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_size(rail, railw, h);
  lv_obj_align(rail, LV_ALIGN_TOP_LEFT, 0, 0);
  static lv_coord_t one[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t two[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t three[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t four[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(rail, one, four);
  tile(rail, Back, &ks::back, nullptr, 0, 0);
  tile(rail, Home, &ks::main, nullptr, 0, 1);
  tile(rail, Macros, &ks::custom_script, nullptr, 0, 2);
  tile(rail, Emergency, &ks::emergency, nullptr, 0, 3);

  flat(parent);
  flat(main_cont);
  lv_obj_set_size(main_cont, LV_PCT(100), LV_PCT(100));
  summary = kspage::readout(main_cont,&ks::extruder,&ks::extruder_1,&ks::bed);
  lv_obj_align(summary,LV_ALIGN_TOP_LEFT,4,0);
  title = lv_label_create(main_cont);
  auto printer = Config::get_instance()->get_json("/default_printer");
  lv_label_set_text(title, printer.is_string() ? printer.get<std::string>().c_str() : "Printer");
  lv_obj_set_width(title, w/3);
  lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(title, LV_ALIGN_TOP_MID, w/9, 3);
  clock_label = lv_label_create(main_cont);
  lv_obj_align(clock_label, LV_ALIGN_TOP_RIGHT, -6, 3);
  kspage::summary = summary;
  kspage::time_label = clock_label;
  clock_timer = lv_timer_create([](lv_timer_t *timer) {
    std::time_t now = std::time(nullptr);
    std::tm t{};
    localtime_r(&now, &t);
    char value[8];
    std::strftime(value, sizeof(value), "%H:%M", &t);
    auto *panel = static_cast<MainPanel*>(timer->user_data);
    auto *label = panel->clock_label;
    if (std::string(value) != lv_label_get_text(label)) lv_label_set_text(label, value);
    kspage::tick();
    panel->refresh_tab_bar();
    for (const auto &entry : panel->sensors) {
      const int v = entry.second->reading();
      if (v != -999) entry.second->update_series(v);
    }
  }, 1000, this);
  lv_timer_ready(clock_timer);
  auto *heading = lv_label_create(main_cont);
  lv_label_set_text(heading, "Temp (°C)");
  lv_obj_align(heading, LV_ALIGN_TOP_LEFT, w*31/100, h/12);
  flat(temp_cont);
  lv_obj_set_pos(temp_cont, 4, h*15/100);
  lv_obj_set_size(temp_cont, w/2-8, h*47/100);
  lv_obj_set_flex_flow(temp_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_add_flag(temp_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(temp_cont, LV_DIR_VER);
  lv_obj_set_style_pad_row(temp_cont, 4, 0);
  flat(temp_chart);
  lv_obj_set_pos(temp_chart, w/16, h*65/100);
  lv_obj_set_size(temp_chart, w*41/100, h*30/100);
  lv_obj_set_style_radius(temp_chart, 0, 0);
  lv_obj_set_style_border_width(temp_chart, 1, 0);
  lv_obj_set_style_border_color(temp_chart, lv_color_hex(0x63686c), 0);
  lv_obj_set_style_line_color(temp_chart, lv_color_hex(0x31373c), LV_PART_MAIN);
  lv_obj_set_style_text_font(temp_chart, &lv_font_montserrat_10, LV_PART_TICKS);
  lv_obj_set_style_size(temp_chart, 0, LV_PART_INDICATOR);
  lv_chart_set_range(temp_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 300);
  lv_chart_set_axis_tick(temp_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 0, 4, 1, true, 30);
  lv_chart_set_div_line_count(temp_chart, 4, 6);
  lv_chart_set_point_count(temp_chart, 300);
  for (int i = 0; i < 6; ++i) {
    auto *tick = lv_label_create(main_cont);
    lv_obj_set_style_text_font(tick, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(tick, lv_color_hex(0xaaaaaa), 0);
    lv_label_set_text(tick, i == 5 ? "Now" : fmt::format("-{}m", 5-i).c_str());
    lv_obj_set_pos(tick, w/16 + w*41*i/500 - (i == 5 ? 15 : 10), h*95/100+2);
  }
  auto group = [&](){
    auto *obj = lv_obj_create(main_cont);
    flat(obj);
    lv_obj_set_pos(obj, w/2, h/13);
    lv_obj_set_size(obj, w/2-5, h-h/13-4);
    lv_obj_set_style_pad_gap(obj, 5, 0);
    lv_obj_set_grid_dsc_array(obj, two, three);
    return obj;
  };
  menu = group();
  tile(menu, Move, &ks::move, "Move", 0, 0);
  tile(menu, Temperature, &ks::heat_up, "Temperature", 1, 0);
  tile(menu, Extrude, &ks::extrude, "Extrude", 0, 1);
  tile(menu, More, &ks::settings, "More", 1, 1);
  tile(menu, Print, &ks::printer, "Print", 0, 2, 2);
  more = group();
  tile(more, Fans, &ks::fan, "Fans", 0, 0);
  tile(more, Led, &ks::light, "LED", 1, 0);
  tile(more, Macros, &ks::custom_script, "Macros", 0, 1);
  tile(more, Console, &ks::console, "Console", 1, 1);
  tile(more, Tune, &ks::fine_tune, "Tune", 0, 2);
  tile(more, Settings, &ks::settings, "Settings", 1, 2);
  lv_obj_add_flag(more, LV_OBJ_FLAG_HIDDEN);
  temperature = group();
  lv_obj_add_flag(temperature, LV_OBJ_FLAG_HIDDEN);
}

void MainPanel::create_sensors(json &temp_sensors) {
  std::lock_guard<std::mutex> lock(lv_lock);
  numpad.hide();
  lv_obj_clean(temperature);
  sensors.clear();
  int heater_index = 0;
  for (auto &sensor : temp_sensors.items()) {
    std::string key = sensor.key();
    bool controllable = sensor.value()["controllable"].template get<bool>();

    uint32_t rgb = key == "extruder" ? 0xed6500 : key == "extruder1" ? 0xed8500 :
                   key == "heater_bed" ? 0x009384 : 0xb10080;
    lv_color_t color_code = lv_color_hex(rgb);
    std::string display_name = sensor.value()["display_name"].get<std::string>();
    const auto *sensor_img = key == "extruder" ? &ks::extruder :
                             key == "extruder1" ? &ks::extruder_1 :
                             key == "heater_bed" ? &ks::bed : &ks::heater;
    lv_chart_series_t *temp_series =
      lv_chart_add_series(temp_chart, color_code, LV_CHART_AXIS_PRIMARY_Y);

    sensors.insert({key, std::make_shared<SensorContainer>(ws, temp_cont, sensor_img, 256,
			   display_name.c_str(), color_code, controllable, false, numpad, key,
                     temp_chart, temp_series)});
    // The left sensor list remains scrollable for printers with additional heaters.
    if (controllable && heater_index < 4) {
      int index = heater_index++;
      auto *box = lv_obj_create(temperature);
      flat(box);
      lv_obj_set_grid_cell(box, LV_GRID_ALIGN_STRETCH, index%2, 1, LV_GRID_ALIGN_STRETCH, index/2, 1);
      lv_obj_set_style_border_side(box, LV_BORDER_SIDE_BOTTOM, 0);
      lv_obj_set_style_border_width(box, 4, 0);
      lv_obj_set_style_border_color(box, color_code, 0);
      lv_obj_set_style_bg_color(box, lv_color_hex(0x324a5e), LV_STATE_PRESSED);
      auto *icon = lv_img_create(box);
      // LVGL 8 cannot zoom alpha-only masks reliably. Expand these small
      // Z-Bolt masks once at their display size, without a transform.
      struct HeaterIcon {
        uint8_t pixels[48*48]{};
        lv_img_dsc_t image{};
        explicit HeaterIcon(const lv_img_dsc_t &src) {
          const unsigned n = src.header.w;
          if (!n || n>24 || src.header.h!=n || src.data_size<n*n) return;
          image.header.cf = LV_IMG_CF_ALPHA_8BIT;
          image.header.w = image.header.h = 2*n;
          image.data = pixels;
          image.data_size = 4*n*n;
          for (unsigned y=0; y<2*n; ++y)
            for (unsigned x=0; x<2*n; ++x)
              pixels[y*2*n+x] = src.data[y/2*n+x/2];
        }
      };
      static const HeaterIcon nozzle(ks::extruder), second(ks::extruder_1), bedIcon(ks::bed), generic(ks::heater);
      const auto &art = key == "extruder" ? nozzle : key == "extruder1" ? second :
                        key == "heater_bed" ? bedIcon : generic;
      lv_img_set_src(icon, &art.image);
      lv_obj_set_style_img_recolor(icon, lv_color_white(), 0);
      lv_obj_set_style_img_recolor_opa(icon, LV_OPA_COVER, 0);
      lv_img_set_size_mode(icon, LV_IMG_SIZE_MODE_REAL);
      lv_obj_align(icon, LV_ALIGN_CENTER, 0, -lv_disp_get_ver_res(nullptr)/35);
      auto *name = lv_label_create(box);
      lv_obj_set_width(name, LV_PCT(98));
      lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
      lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
      lv_label_set_text(name, display_name.c_str());
      lv_obj_align(name, LV_ALIGN_CENTER, 0, lv_disp_get_ver_res(nullptr)/17);
      lv_obj_add_event_cb(box, [](lv_event_t *event) {
        auto *sensor = static_cast<SensorContainer*>(event->user_data);
        lv_event_send(sensor->get_sensor(), LV_EVENT_CLICKED, nullptr);
      }, LV_EVENT_CLICKED, sensors.at(key).get());
    }
  }
  int row = heater_index > 2 ? 2 : 1;
  tile(temperature, Cooldown, &ks::cool_down, "Cooldown", 0, row, row == 2 ? 1 : 2);
  tile(temperature, Back, &ks::back, "Back", row == 2 ? 1 : 0, 2, row == 2 ? 1 : 2);
}

void MainPanel::create_fans(json &fans) {
  fan_panel.create_fans(fans);
}

void MainPanel::create_leds(json &leds) {
  led_panel.init(leds);
}

void MainPanel::enable_spoolman() {
  spoolman_panel.init();
  setting_panel.enable_spoolman();
  extruder_panel.enable_spoolman();
}
