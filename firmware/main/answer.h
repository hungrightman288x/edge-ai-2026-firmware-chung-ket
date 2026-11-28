/* Dap an theo the le VI.3. Tham chieu Python: answer() trong tools/_chungket/answer_ref.py */
#pragma once
#include <stddef.h>
#include "detect_dfl.h"
#include "text_norm.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NUM_INTENTS 5
extern const char *const INTENT_NAMES[NUM_INTENTS];   /* COUNT EXIST LIST LOCATION OUT_OF_SCOPE */
extern const char *const CLASS_NAMES[DET_NC];          /* = classes.txt */

/* d: box da qua nguong + NMS, xep diem giam dan, toa do tren anh img_w rong */
void make_answer(int intent, const question_t *q, const det_t *d, int n, int img_w, char *out, size_t sz);

#ifdef __cplusplus
}
#endif
