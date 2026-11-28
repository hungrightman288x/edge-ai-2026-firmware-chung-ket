#include "answer.h"
#include <stdio.h>
#include <string.h>

const char *const INTENT_NAMES[NUM_INTENTS] = {"COUNT", "EXIST", "LIST", "LOCATION", "OUT_OF_SCOPE"};
const char *const CLASS_NAMES[DET_NC] = {"bottle", "cup", "phone", "book", "mouse", "box", "toy_car"};
static const char *const REGION_NAMES[3] = {"ben trai", "o giua", "ben phai"};
static const char *const NO_OBJECT = "Khong co";   /* CHUA_RO: LOCATION khi khong thay vat */

static int zone(const det_t *b, int img_w)
{
    float cx = (b->x1 + b->x2) / 2;
    return cx < img_w / 3.f ? 0 : cx > 2.f * img_w / 3.f ? 2 : 1;
}

void make_answer(int intent, const question_t *q, const det_t *d, int n, int img_w, char *out, size_t sz)
{
    const char *name = INTENT_NAMES[intent];
    if (!strcmp(name, "OUT_OF_SCOPE")) { snprintf(out, sz, "OOS"); return; }
    if (!strcmp(name, "LOCATION")) {
        int best = -1;   /* d da xep diem giam dan -> box dau tien hop le la box diem cao nhat */
        for (int i = 0; i < n && best < 0; i++)
            if (!q->n_asked || d[i].cls == q->asked[0]) best = i;
        snprintf(out, sz, "%s", best < 0 ? NO_OBJECT : REGION_NAMES[zone(&d[best], img_w)]);
        return;
    }
    int cnt[DET_NC] = {0};
    for (int i = 0; i < n; i++)
        if (q->region < 0 || zone(&d[i], img_w) == q->region) cnt[d[i].cls]++;
    int total = 0;
    for (int c = 0; c < DET_NC; c++) total += cnt[c];
    if (!strcmp(name, "LIST")) {
        size_t p = 0;
        out[0] = 0;
        for (int c = 0; c < DET_NC; c++)
            if (cnt[c] && p < sz) p += snprintf(out + p, sz - p, "%s%d %s", p ? ", " : "", cnt[c], CLASS_NAMES[c]);
        if (!total) snprintf(out, sz, "%s", NO_OBJECT);
        return;
    }
    int asked_sum = 0, all_present = 1;
    for (int i = 0; i < q->n_asked; i++) { asked_sum += cnt[q->asked[i]]; all_present &= cnt[q->asked[i]] > 0; }
    if (!strcmp(name, "COUNT")) {   /* CHUA_RO nhieu lop: cong; khong nhac lop: dem moi vat */
        snprintf(out, sz, "%d", q->n_asked ? asked_sum : total);
    } else {                         /* EXIST; CHUA_RO nhieu lop: "Co" khi moi lop duoc hoi deu co */
        snprintf(out, sz, "%s", (q->n_asked ? all_present : total > 0) ? "Co" : "Khong");
    }
}
