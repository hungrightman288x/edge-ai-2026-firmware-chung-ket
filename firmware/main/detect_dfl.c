#include "detect_dfl.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static float deq(const qtensor_t *t, int i) { return (t->data[i] - t->zero_point) * t->scale; }

/* Khoang cach ky vong 1 canh: softmax tren reg_max bin roi sum(i * p_i) (nhu decode() Python) */
static float dfl_side(const qtensor_t *t, int base, int reg_max)
{
    float v[16], m = -1e30f, s = 0, e = 0;
    for (int i = 0; i < reg_max; i++) { v[i] = deq(t, base + i); if (v[i] > m) m = v[i]; }
    for (int i = 0; i < reg_max; i++) { v[i] = expf(v[i] - m); s += v[i]; }
    for (int i = 0; i < reg_max; i++) e += (v[i] / s) * (float)i;
    return e;
}

static int by_score(const void *pa, const void *pb)
{
    const det_cand_t *a = (const det_cand_t *)pa, *b = (const det_cand_t *)pb;
    if (a->score != b->score) return a->score > b->score ? -1 : 1;
    if (a->anchor != b->anchor) return a->anchor < b->anchor ? -1 : 1;
    return (int)a->cls - (int)b->cls;
}

static float iou_of(const float *a, const float *b)
{
    float w = fminf(a[2], b[2]) - fmaxf(a[0], b[0]);
    float h = fminf(a[3], b[3]) - fmaxf(a[1], b[1]);
    if (w <= 0 || h <= 0) return 0;
    float inter = w * h;
    float u = (a[2] - a[0]) * (a[3] - a[1]) + (b[2] - b[0]) * (b[3] - b[1]) - inter;
    return u > 0 ? inter / u : 0;
}

int dfl_decode_nms(const qtensor_t outs[6], const int strides[3], int reg_max, int pad_top, int img_w, int img_h,
                   float conf, float iou, det_t *out, int max_det, det_work_t *w, const det_post_t *post)
{
    if (reg_max > 16) return -1;
    float thr[DET_NC];
    for (int c = 0; c < DET_NC; c++) thr[c] = post && post->conf_cls[c] > 0 ? post->conf_cls[c] : conf;
    float iou_x = post ? post->iou_xcls : 1.0f, area_min = post && post->min_area > 0 ? post->min_area * img_w * img_h : 0;
    w->n = 0;
    int anchor0 = 0;
    for (int lv = 0; lv < 3; lv++) {
        const qtensor_t *tb = &outs[2 * lv], *tc = &outs[2 * lv + 1];
        if (tc->c != DET_NC || tb->c != 4 * reg_max || anchor0 + tc->h * tc->w > DET_MAX_ANCHORS) return -1;
        /* sigmoid cua 256 gia tri int8 -> bang tra (cung cong thuc, chi tinh truoc) */
        float sig[256];
        for (int q = -128; q < 128; q++) sig[q + 128] = 1.f / (1.f + expf(-((q - tc->zero_point) * tc->scale)));
        for (int y = 0; y < tc->h; y++)
            for (int x = 0; x < tc->w; x++) {
                int cell = y * tc->w + x, a = anchor0 + cell, have_box = 0;
                for (int c = 0; c < DET_NC; c++) {
                    float s = sig[tc->data[cell * tc->c + c] + 128];
                    if (!(s > thr[c])) continue;
                    if (!have_box) {   /* chi giai ma DFL cho anchor co it nhat 1 lop qua nguong */
                        int base = cell * tb->c;
                        float l = dfl_side(tb, base, reg_max), t = dfl_side(tb, base + reg_max, reg_max);
                        float r = dfl_side(tb, base + 2 * reg_max, reg_max), b = dfl_side(tb, base + 3 * reg_max, reg_max);
                        float gx = x + 0.5f, gy = y + 0.5f, st = (float)strides[lv];
                        w->box[a][0] = (gx - l) * st; w->box[a][1] = (gy - t) * st;
                        w->box[a][2] = (gx + r) * st; w->box[a][3] = (gy + b) * st;
                        have_box = 1;
                    }
                    w->cand[w->n++] = (det_cand_t){s, (uint16_t)a, (uint8_t)c};
                }
            }
        anchor0 += tc->h * tc->w;
    }
    qsort(w->cand, w->n, sizeof(det_cand_t), by_score);
    /* NMS theo lop tren toa do chua kep (nhu batched_nms) [+ NMS giua cac lop neu iou_x < 1], giu toi da max_det, roi moi kep +
     * bo box rong (nhu postprocess) [+ bo box nho hon area_min] */
    int keep[DET_MAX_BOXES], nk = 0;
    if (max_det > DET_MAX_BOXES) max_det = DET_MAX_BOXES;
    for (int i = 0; i < w->n && nk < max_det; i++) {
        const det_cand_t *ci = &w->cand[i];
        int ok = 1;
        for (int j = 0; j < nk && ok; j++) {
            const det_cand_t *cj = &w->cand[keep[j]];
            float v = iou_of(w->box[ci->anchor], w->box[cj->anchor]);
            if (cj->cls == ci->cls ? v > iou : v > iou_x) ok = 0;
        }
        if (ok) keep[nk++] = i;
    }
    int k = 0;
    for (int i = 0; i < nk; i++) {
        const det_cand_t *c = &w->cand[keep[i]];
        const float *bx = w->box[c->anchor];
        float x1 = fminf(fmaxf(bx[0], 0), (float)img_w), x2 = fminf(fmaxf(bx[2], 0), (float)img_w);
        float y1 = fminf(fmaxf(bx[1] - pad_top, 0), (float)img_h), y2 = fminf(fmaxf(bx[3] - pad_top, 0), (float)img_h);
        if (x2 > x1 && y2 > y1 && (x2 - x1) * (y2 - y1) >= area_min) out[k++] = (det_t){c->cls, c->score, x1, y1, x2, y2};
    }
    return k;
}
