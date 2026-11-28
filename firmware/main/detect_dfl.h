/* Giai ma dau ra detector (YOLO DFL 3 tang) + NMS theo lop. Thuan C, test duoc tren may host.
 * Tham chieu Python: decode() + nms() + postprocess() cua tools/_vl_v1_r2_step1.py (ham pipeline da nop vong loai). */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DET_NC 7
#define DET_MAX_BOXES 100
#if defined(__has_include)
#if __has_include("model_meta.h")
#include "model_meta.h"   /* DET_NUM_ANCHORS cua model dang nhung */
#endif
#endif
#ifdef DET_NUM_ANCHORS
#define DET_MAX_ANCHORS DET_NUM_ANCHORS   /* R2: 32x40 + 16x20 + 8x10 = 1680; P2P4: 64x80 + 32x40 + 16x20 = 6720 */
#else
#define DET_MAX_ANCHORS 1680
#endif

typedef struct { int cls; float score, x1, y1, x2, y2; } det_t;   /* toa do pixel tren anh 320x240 */

typedef struct {
    const int8_t *data;   /* NHWC, batch 1 */
    int h, w, c;
    float scale;
    int zero_point;
} qtensor_t;

typedef struct { float score; uint16_t anchor; uint8_t cls; } det_cand_t;

/* Nut hau xu ly (viec 4, 19/11; chon tren val camera o buoc 4.6). NULL = hanh vi cu (chi conf + NMS theo lop).
 * Ban Python chep dung tung buoc: tools/_chungket/hau_xu_ly.py loc_c(). */
typedef struct {
    float conf_cls[DET_NC];   /* > 0: nguong rieng cua lop (thay conf chung); <= 0: dung conf chung */
    float iou_xcls;           /* NMS giua cac lop: bo box neu IoU > iou_xcls voi box LOP KHAC diem cao hon da giu; >= 1 = tat */
    float min_area;           /* bo box (sau khi kep) co dien tich < min_area * img_w * img_h; <= 0 = tat */
} det_post_t;

typedef struct {   /* bo nho tam ~121 KB voi R2, ~484 KB voi P2P4 (PSRAM tren board), cap phat 1 lan; du cho MOI cap (anchor, lop) -> khong cat ung vien */
    float box[DET_MAX_ANCHORS][4];
    det_cand_t cand[DET_MAX_ANCHORS * DET_NC];
    int n;
} det_work_t;

/* outs: [box_P3, cls_P3, box_P4, cls_P4, box_P5, cls_P5]; strides {8,16,32}.
 * Box tinh tren anh da dem (pad_top hang tren), roi tru pad_top, kep vao img_w x img_h, bo box rong (nhu postprocess).
 * Lop lay khi sigmoid > conf (chat, nhu Python); NMS theo lop, IoU > iou thi bo; toi da max_det box, xep diem giam dan
 * (diem bang nhau: anchor nho truoc, roi lop nho truoc = thu tu np.nonzero + sort on dinh cua torchvision).
 * Tra ve so box, < 0 neu loi. */
int dfl_decode_nms(const qtensor_t outs[6], const int strides[3], int reg_max, int pad_top, int img_w, int img_h,
                   float conf, float iou, det_t *out, int max_det, det_work_t *work, const det_post_t *post);

#ifdef __cplusplus
}
#endif
