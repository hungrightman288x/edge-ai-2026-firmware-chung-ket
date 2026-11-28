#pragma once
#include "esp_err.h"

/* Khoi tao OV7670 (QVGA 320x240 RGB565 = dung kich thuoc input detection) va mo server
 * MJPEG http://<ip>:81/stream. Loi -> tra ve ma loi, phan con lai cua firmware van chay.
 * Chua noi vao detect/intent: sau nay esp_camera_fb_get() -> RGB565 -> RGB888 -> infer_detect(). */
esp_err_t camera_web_start(void);

#include <stdbool.h>
#include <stdint.h>
typedef void (*camera_frame_fn)(const uint8_t *rgb565be, void *arg);   /* goi khi dang giu frame 320x240 RGB565 big-endian */
bool camera_ok(void);
void camera_pause_stream(bool pause);
/* Chup 1 frame MOI (bo 1 frame cu) va goi fn trong luc giu frame. */
esp_err_t camera_grab(camera_frame_fn fn, void *arg);
