#pragma once
/* Cau hinh model chung ket (ban cua doi, thay ban baseline BTC). Thong tin model tu sinh: models/model_meta.h */
#include "det_model.h"
#include "textcnn_model.h"
#include "vocab.h"
#include "model_meta.h"

#define DET_MODEL_DATA   det_model
#define DET_MODEL_LEN    det_model_len
#define TXT_MODEL_DATA   textcnn_model

#define DET_ARENA_KB     2048   /* PSRAM; dat lai = arena_used_bytes do tren board + 10% */
#define TXT_ARENA_KB     64

/* Nguong tra loi (diem lop sau sigmoid > ANSWER_CONF; NMS theo lop IoU > ANSWER_IOU thi bo).
 * Tam lay theo thresholds.json vong loai; chon lai tren anh camera o GD4. */
#define ANSWER_CONF      0.35f
#define ANSWER_IOU       0.4f
/* Nut hau xu ly cua duong tra loi /ask (viec 4, 19/11; chon tren val camera o buoc 4.6 bang tools/_chungket/chon_nguong.py).
 * Mac dinh = TAT (hanh vi cu). Ban Python: tools/_chungket/hau_xu_ly.py (cham_mo_phong.py doc cac gia tri nay). */
#define ANSWER_CONF_CLASS {0, 0, 0, 0, 0, 0, 0}   /* bottle cup phone book mouse box toy_car; > 0 = nguong rieng thay ANSWER_CONF */
#define ANSWER_IOU_XCLS  1.0f   /* NMS giua cac lop: bo box neu IoU > gia tri nay voi box lop khac diem cao hon; >= 1 = tat */
#define ANSWER_MIN_AREA  0.0f   /* bo box co dien tich < ti le nay x dien tich anh; 0 = tat */

/* I.6 (19/11): xac suat softmax lop intent cao nhat < nguong nay -> OUT_OF_SCOPE (0 = tat). Chon tren bo dev bang
 * tools/_chungket/intent_nguong.py (0 cau dung bi lam sai; giu rieng v3: 0 mat / 1 duoc). Chi hop voi intent_i1_lan3. */
#define INTENT_REJECT_P  0.40f

/* Toc do (viec 3, 19/11): trang thai LUC KHOI DONG; doi luc chay bang GET /cfg?dual=0|1&wpsram=0|1 de do A/B tren board.
 * Ca hai khong doi ket qua (esp-nn 2 nhan trung tung bit; trong so chi doi noi dat). Dat 1 sau khi do tren board thay nhanh hon. */
#define BOOT_DUAL_CORE     1   /* 20/11: do tren board thi, s42 + A1bc trung byte 200/200 */
#define BOOT_WEIGHTS_PSRAM 1

/* Op cua 2 model (doc tu file .tflite): detection ADD CONCATENATION CONV_2D DEPTHWISE_CONV_2D MAX_POOL_2D PAD PADV2
 * QUANTIZE RESIZE_NEAREST_NEIGHBOR STRIDED_SLICE; TextCNN them FULLY_CONNECTED GATHER RESHAPE */
#define RESOLVER_SIZE    13
#define REGISTER_OPS(r) do { \
    (r).AddAdd(); (r).AddConcatenation(); (r).AddConv2D(); (r).AddDepthwiseConv2D();   \
    (r).AddMaxPool2D(); (r).AddPad(); (r).AddPadV2(); (r).AddQuantize();               \
    (r).AddResizeNearestNeighbor(); (r).AddStridedSlice();                             \
    (r).AddFullyConnected(); (r).AddGather(); (r).AddReshape();                        \
} while (0)
