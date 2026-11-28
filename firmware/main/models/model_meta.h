/* TU SINH boi tools/_chungket/export_c.py - khong sua tay */
#pragma once
#define DET_IN_H 240
#define DET_IN_W 320
#define DET_PAD_TOP 8   /* model tu dem 8 hang tren/duoi (gia tri 114) */
#define DET_REG_MAX 4
#define DET_NUM_LEVELS 3
#define DET_STRIDES_INIT {8, 16, 32}
#define DET_NUM_ANCHORS 1680   /* tong H*W 3 tang (input da dem) */
/* chi so output TFLite theo thu tu box_P3, cls_P3, box_P4, cls_P4, box_P5, cls_P5 */
#define DET_OUT_INDEX_INIT {0, 1, 2, 3, 4, 5}
#define TXT_SEQ_LEN 24
#define DET_SHA256 "015c4edf698b0a27313279fb3a160dfe72da22b3518de4388edc2d42dab62268"
#define TXT_SHA256 "21b8f20fc13ed020254dcf0c36a0a421e5720e7e3843b4e3da2d8f4ddfdfe954"
#define DET_SOURCE "weights/epoch100.pt"
/* box P3: output[0] shape [1, 32, 40, 16] scale 0.0725227222 zero -27 */
/* cls P3: output[1] shape [1, 32, 40, 7] scale 0.117974162 zero 105 */
/* box P4: output[2] shape [1, 16, 20, 16] scale 0.0738233253 zero -27 */
/* cls P4: output[3] shape [1, 16, 20, 7] scale 0.11930979 zero 103 */
/* box P5: output[4] shape [1, 8, 10, 16] scale 0.0606024526 zero -26 */
/* cls P5: output[5] shape [1, 8, 10, 7] scale 0.116305709 zero 102 */
