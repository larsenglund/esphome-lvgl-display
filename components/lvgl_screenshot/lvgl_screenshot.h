#pragma once

#include <atomic>

#include "esphome/core/component.h"
#include "esphome/components/lvgl/lvgl_esphome.h"
#include "esphome/components/web_server_base/web_server_base.h"

namespace esphome {
namespace lvgl_screenshot {

/// Serves LVGL's screen (including the top layer) as a 16-bit BMP at /screenshot.
///
/// The web server task asks the main loop to invalidate one band of rows, LVGL redraws it, and a hook on
/// LVGL's flush callback copies those rows into a small buffer before they go to the display.
class LvglScreenshot : public AsyncWebHandler, public Component {
 public:
  explicit LvglScreenshot(web_server_base::WebServerBase *base) : base_(base) {}
  void set_lvgl(lvgl::LvglComponent *lvgl) { this->lvgl_ = lvgl; }

  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::WIFI - 1.0f; }

  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;

 protected:
  enum State : int { IDLE, REQUESTED, CAPTURING, DONE };

  static void flush_hook_(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p);
  void capture_(const lv_area_t *area, const lv_color_t *pixels);

  web_server_base::WebServerBase *base_;
  lvgl::LvglComponent *lvgl_{nullptr};
  lv_disp_t *disp_{nullptr};
  void (*original_flush_)(lv_disp_drv_t *, const lv_area_t *, lv_color_t *){nullptr};

  // Shared between the web server task (sets up a band, waits for DONE) and the main loop (invalidates
  // the band, then copies pixels in the flush hook). `state_` hands the band over in both directions.
  std::atomic<int> state_{IDLE};
  std::atomic<bool> in_capture_{false};  // the flush hook is copying into band_ right now
  uint16_t *band_{nullptr};
  uint16_t *row_pixels_{nullptr};
  int width_{0};
  int band_y0_{0};
  int band_rows_{0};
  int rows_done_{0};
};

}  // namespace lvgl_screenshot
}  // namespace esphome
