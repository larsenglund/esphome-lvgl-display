"""Serve what LVGL draws as a BMP image at http://<device>/screenshot.

Works with any display, also SPI panels that keep no frame buffer in the ESP32's memory (such as the
GC9A01A on the ESP32-2424S012): it asks LVGL to redraw the screen a band of rows at a time and copies
the pixels on their way to the display. Needs only a band buffer (about 11 kB for 240 px wide).
"""

import esphome.codegen as cg
from esphome.components import socket, web_server_base
from esphome.components.lvgl.lvcode import LvglComponent
from esphome.components.web_server_base import CONF_WEB_SERVER_BASE_ID
import esphome.config_validation as cv
from esphome.const import CONF_ID

DEPENDENCIES = ["network", "lvgl"]
AUTO_LOAD = ["web_server_base", "socket"]

CONF_LVGL_ID = "lvgl_id"

lvgl_screenshot_ns = cg.esphome_ns.namespace("lvgl_screenshot")
LvglScreenshot = lvgl_screenshot_ns.class_("LvglScreenshot", cg.Component)

CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(LvglScreenshot),
            cv.GenerateID(CONF_WEB_SERVER_BASE_ID): cv.use_id(
                web_server_base.WebServerBase
            ),
            cv.GenerateID(CONF_LVGL_ID): cv.use_id(LvglComponent),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.only_with_esp_idf,
    socket.consume_sockets(2, "lvgl_screenshot"),
)


async def to_code(config):
    base = await cg.get_variable(config[CONF_WEB_SERVER_BASE_ID])
    var = cg.new_Pvariable(config[CONF_ID], base)
    await cg.register_component(var, config)
    lvgl = await cg.get_variable(config[CONF_LVGL_ID])
    cg.add(var.set_lvgl(lvgl))
