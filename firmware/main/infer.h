#pragma once
#include <stdint.h>
#include "detect_dfl.h"
#include "text_norm.h"

#ifdef __cplusplus
extern "C" {
#endif

#define IMG_W 320
#define IMG_H 240
#define IMG_BYTES (IMG_W * IMG_H * 3)

int infer_init(void);                                       /* 0 = ok */
/* Toc do (do tren board, mac dinh TAT ca hai; bat/tat luc chay qua GET /cfg). Tra ve trang thai sau khi dat. */
int infer_set_dual_core(int on);                            /* esp-nn chia kernel cho 2 nhan (trung tung bit) */
int infer_dual_core_active(void);
int infer_set_det_weights_psram(int on);                    /* chep trong so detection flash -> PSRAM, dung lai interpreter */
int infer_det_weights_psram(void);
unsigned infer_det_arena_used(void);
unsigned infer_txt_arena_used(void);
/* Nap anh vao input detector. rgb888: R G B theo hang. rgb565be: frame OV7670 (big-endian); copy888 (co the NULL)
 * nhan ban RGB888 da doi de luu/hien thi. Dung 1 ham doi mau duy nhat cho ca suy luan va thu du lieu. */
void infer_det_load_rgb888(const uint8_t *rgb888);
void infer_det_load_rgb565be(const uint8_t *rgb565be, uint8_t *copy888);
void rgb565be_to_rgb888(const uint8_t *src, uint8_t *dst, int n_pixels);
int infer_det_invoke(void);                                       /* chay detector tren input da nap; 0 = ok */
int infer_det_outputs(qtensor_t q[6]);                            /* 6 dau ra int8 theo thu tu box_P3, cls_P3, ...; 0 = ok */
/* giai ma + NMS lan Invoke gan nhat; so box, <0 loi. use_post = 1: them nut hau xu ly cua model_config.h (ANSWER_CONF_CLASS,
 * ANSWER_IOU_XCLS, ANSWER_MIN_AREA); 0: chi conf + NMS theo lop (de so voi Python bang /run). */
int infer_det_decode(float conf, float iou, det_t *out, int max, int use_post);
int infer_detect(float conf, float iou, det_t *out, int max);     /* = invoke + decode, CO nut hau xu ly (duong /ask) */
int infer_intent(const question_t *q);                            /* index INTENT_NAMES, <0 loi */

#ifdef __cplusplus
}
#endif
