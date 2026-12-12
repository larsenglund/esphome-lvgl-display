#include "lvgl_screenshot.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>

#include <esp_http_server.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome {
namespace lvgl_screenshot {

static_assert(LV_COLOR_DEPTH == 16, "lvgl_screenshot needs color_depth: 16");

static const char *const TAG = "lvgl_screenshot";
static const char *const PATH = "/screenshot";
static const int BAND_ROWS = 24;
static const uint32_t BAND_TIMEOUT_MS = 2000;

static LvglScreenshot *instance = nullptr;  // NOLINT

void LvglScreenshot::setup() {
  instance = this;
  this->base_->init();
  this->base_->add_handler(this);
}

void LvglScreenshot::dump_config() { ESP_LOGCONFIG(TAG, "LVGL screenshot at http://<device>%s", PATH); }

void LvglScreenshot::loop() {
  // LVGL's display is registered during LVGL's setup; hook its flush callback once it exists
  if (this->disp_ == nullptr) {
    lv_disp_t *disp = lv_disp_get_default();
    if (disp == nullptr || disp->driver == nullptr || disp->driver->flush_cb == nullptr)
      return;
    this->disp_ = disp;
    this->original_flush_ = disp->driver->flush_cb;
    disp->driver->flush_cb = &LvglScreenshot::flush_hook_;
  }
  if (this->state_.load(std::memory_order_acquire) == REQUESTED) {
    // Redraw the band on LVGL's next refresh; the flush hook collects its rows
    lv_area_t area{0, (lv_coord_t) this->band_y0_, (lv_coord_t) (this->width_ - 1),
                   (lv_coord_t) (this->band_y0_ + this->band_rows_ - 1)};
    _lv_inv_area(this->disp_, &area);
    this->state_.store(CAPTURING, std::memory_order_release);
  }
}

void LvglScreenshot::flush_hook_(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
  if (instance != nullptr) {
    // Flag first, then check the state: the web server task frees the band only after setting DONE
    // and seeing this flag cleared
    instance->in_capture_.store(true);
    if (instance->state_.load() == CAPTURING)
      instance->capture_(area, color_p);
    instance->in_capture_.store(false);
    instance->original_flush_(drv, area, color_p);
  }
}

void LvglScreenshot::capture_(const lv_area_t *area, const lv_color_t *pixels) {
  const int area_width = lv_area_get_width(area);
  const int y_from = std::max<int>(area->y1, this->band_y0_);
  const int y_to = std::min<int>(area->y2, this->band_y0_ + this->band_rows_ - 1);
  const int x_from = std::max<int>(area->x1, 0);
  const int x_to = std::min<int>(area->x2, this->width_ - 1);
  if (y_from > y_to || x_from > x_to)
    return;
  for (int y = y_from; y <= y_to; y++) {
    const int row = y - this->band_y0_;
    const lv_color_t *src = pixels + (y - area->y1) * area_width + (x_from - area->x1);
    uint16_t *dst = this->band_ + row * this->width_ + x_from;
    for (int x = x_from; x <= x_to; x++, src++, dst++) {
#if LV_COLOR_16_SWAP
      *dst = __builtin_bswap16(src->full);
#else
      *dst = src->full;
#endif
    }
    // A row is complete once every column has been drawn
    const int before = this->row_pixels_[row];
    this->row_pixels_[row] = std::min<int>(this->width_, before + (x_to - x_from + 1));
    if (before < this->width_ && this->row_pixels_[row] == this->width_)
      this->rows_done_++;
  }
  if (this->rows_done_ >= this->band_rows_)
    this->state_.store(DONE, std::memory_order_release);
}

bool LvglScreenshot::canHandle(AsyncWebServerRequest *request) const {
  return request->method() == HTTP_GET && request->url() == PATH;
}

void LvglScreenshot::handleRequest(AsyncWebServerRequest *request) {
  if (this->disp_ == nullptr) {
    request->send(503, "text/plain", "LVGL not ready");
    return;
  }
  if (this->lvgl_ != nullptr && this->lvgl_->is_paused()) {
    request->send(503, "text/plain", "Screen is off (LVGL paused), touch it or call the wake_screen action");
    return;
  }
  int expected = IDLE;
  if (!this->state_.compare_exchange_strong(expected, DONE)) {
    request->send(503, "text/plain", "Another screenshot is in progress");
    return;
  }

  const int width = lv_disp_get_hor_res(this->disp_);
  const int height = lv_disp_get_ver_res(this->disp_);
  std::unique_ptr<uint16_t[]> band(new (std::nothrow) uint16_t[width * BAND_ROWS]);
  std::unique_ptr<uint16_t[]> row_pixels(new (std::nothrow) uint16_t[BAND_ROWS]);
  if (!band || !row_pixels) {
    this->state_.store(IDLE, std::memory_order_release);
    request->send(503, "text/plain", "Out of memory");
    return;
  }
  this->band_ = band.get();
  this->row_pixels_ = row_pixels.get();
  this->width_ = width;

  // RGB565 BMP with bit field masks, rows stored top to bottom (negative height)
  const uint32_t row_bytes = width * 2;
  const uint32_t image_bytes = row_bytes * height;
  uint8_t header[66] = {};
  auto put16 = [&header](size_t at, uint16_t value) {
    header[at] = value & 0xFF;
    header[at + 1] = value >> 8;
  };
  auto put32 = [&header](size_t at, uint32_t value) {
    for (size_t i = 0; i < 4; i++)
      header[at + i] = (value >> (8 * i)) & 0xFF;
  };
  header[0] = 'B';
  header[1] = 'M';
  put32(2, sizeof(header) + image_bytes);
  put32(10, sizeof(header));
  put32(14, 40);
  put32(18, width);
  put32(22, static_cast<uint32_t>(-static_cast<int32_t>(height)));
  put16(26, 1);
  put16(28, 16);
  put32(30, 3);  // BI_BITFIELDS
  put32(34, image_bytes);
  put32(54, 0xF800);
  put32(58, 0x07E0);
  put32(62, 0x001F);

  httpd_req_t *req = *request;
  httpd_resp_set_type(req, "image/bmp");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  bool ok = httpd_resp_send_chunk(req, reinterpret_cast<const char *>(header), sizeof(header)) == ESP_OK;

  for (int y0 = 0; ok && y0 < height; y0 += BAND_ROWS) {
    const int rows = std::min(BAND_ROWS, height - y0);
    this->band_y0_ = y0;
    this->band_rows_ = rows;
    this->rows_done_ = 0;
    std::memset(this->row_pixels_, 0, sizeof(uint16_t) * BAND_ROWS);
    this->state_.store(REQUESTED, std::memory_order_release);

    const uint32_t start = millis();
    while (this->state_.load(std::memory_order_acquire) != DONE) {
      if (millis() - start > BAND_TIMEOUT_MS) {
        ESP_LOGW(TAG, "LVGL did not redraw rows %d-%d in time", y0, y0 + rows - 1);
        ok = false;
        break;
      }
      vTaskDelay(pdMS_TO_TICKS(5));
    }
    if (ok && httpd_resp_send_chunk(req, reinterpret_cast<const char *>(this->band_), rows * row_bytes) != ESP_OK) {
      ESP_LOGW(TAG, "Client went away during screenshot");
      ok = false;
    }
  }
  // Stop the main loop from touching the buffers before they are freed
  this->state_.store(DONE);
  while (this->in_capture_.load())
    vTaskDelay(1);
  if (ok)
    httpd_resp_send_chunk(req, nullptr, 0);
  this->band_ = nullptr;
  this->row_pixels_ = nullptr;
  this->state_.store(IDLE, std::memory_order_release);
}

}  // namespace lvgl_screenshot
}  // namespace esphome
