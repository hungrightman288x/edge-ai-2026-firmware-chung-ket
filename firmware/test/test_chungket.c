/* Test host: phan C cua firmware chung ket phai trung tham chieu Python (du lieu mau tu tools/_chungket/make_golden.py).
 * Build (thu muc chungket/firmware):
 *   gcc -O2 -Wall -Wextra -I main -I main/models test/test_chungket.c main/text_norm.c main/detect_dfl.c main/answer.c \
 *       -x c main/models/vocab.cc main/models/phrases.cc -lm -o test_chungket
 *   ./test_chungket test/golden
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "answer.h"
#include "detect_dfl.h"
#include "model_meta.h"
#include "text_norm.h"
#include "model_config.h"   /* ANSWER_CONF/IOU + nut hau xu ly cua duong /ask */

#define SEQ 24
#define MAX_IMG 512
static int fails;

static char *next_field(char **s)
{
    char *f = *s, *t = strchr(f, '\t');
    if (t) { *t = 0; *s = t + 1; } else *s = f + strlen(f);
    return f;
}

static void chomp(char *s) { size_t n = strlen(s); while (n && (s[n - 1] == '\n' || s[n - 1] == '\r')) s[--n] = 0; }

static void test_text(const char *dir)
{
    char path[512], line[4096];
    snprintf(path, sizeof path, "%s/text.tsv", dir);
    FILE *f = fopen(path, "rb");
    if (!f) { printf("thieu %s\n", path); fails++; return; }
    int n = 0, bad = 0;
    while (fgets(line, sizeof line, f)) {
        chomp(line);
        char *s = line, *q = next_field(&s), *clean = next_field(&s), *ids = next_field(&s), *asked = next_field(&s),
             *reg = next_field(&s);
        question_t qq;
        question_parse(q, SEQ, &qq);
        int ok = !strcmp(qq.clean, clean);
        char *e = ids;
        for (int i = 0; i < SEQ; i++) ok &= qq.ids[i] == strtol(e, &e, 10);
        char buf[64] = "";
        for (int i = 0; i < qq.n_asked; i++) snprintf(buf + strlen(buf), sizeof buf - strlen(buf), "%s%d", i ? "," : "", qq.asked[i]);
        ok &= !strcmp(buf, asked) && qq.region == atoi(reg);
        if (!ok && bad++ < 10) printf("  TEXT khac: [%s] C clean=[%s] asked=[%s] region=%d | Py clean=[%s] asked=[%s] region=%s\n",
                                      q, qq.clean, buf, qq.region, clean, asked, reg);
        n++;
    }
    fclose(f);
    printf("text.tsv: %d/%d cau trung Python\n", n - bad, n);
    fails += bad;
}

/* Chi C: byte UTF-8 loi doc nhu Latin-1 (client gui cp1252). Python khong co doi chieu vi the le bat buoc UTF-8. */
static void test_latin1(void)
{
    static const struct { const char *in, *clean; int region; } cases[] = {
        {"C\xf3 bao nhi\xeau chai b\xean tr\xe1i?", "co bao nhieu chai ben trai", 0},
        {"\xd0i\xea\xf1 tho\xe0i \xf4 \xf0\xe2u", "dien thoai o dau", -1},   /* 0xD0/0xF0 = D/d gach (cp1258) */
        {"chai\xff", "chaiy", -1},     /* 0xFF = y: chu cai -> dinh vao tu, nhu Python voi ky tu Latin */
        {"coc\xc3", "coca", -1},       /* byte dau UTF-8 bi cat o cuoi chuoi -> Latin-1 A nga -> a */
    };
    int bad = 0;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        question_t q;
        question_parse(cases[i].in, SEQ, &q);
        if (strcmp(q.clean, cases[i].clean) || q.region != cases[i].region) {
            printf("  LATIN1 khac: [%s] -> [%s] region %d, can [%s] %d\n", cases[i].in, q.clean, q.region, cases[i].clean,
                   cases[i].region);
            bad++;
        }
    }
    printf("latin1: %d/%d\n", (int)(sizeof cases / sizeof cases[0]) - bad, (int)(sizeof cases / sizeof cases[0]));
    fails += bad;
}

typedef struct { qtensor_t t[6]; } img_out_t;
static img_out_t imgs[MAX_IMG];
static int n_imgs;
static det_work_t work;

static void load_det(const char *dir)
{
    char path[512];
    snprintf(path, sizeof path, "%s/det.bin", dir);
    FILE *f = fopen(path, "rb");
    if (!f || fread(&n_imgs, 4, 1, f) != 1 || n_imgs > MAX_IMG) { printf("loi doc %s\n", path); exit(1); }
    for (int k = 0; k < n_imgs; k++)
        for (int j = 0; j < 6; j++) {
            qtensor_t *t = &imgs[k].t[j];
            int hwc[3];
            if (fread(hwc, 4, 3, f) != 3 || fread(&t->scale, 4, 1, f) != 1 || fread(&t->zero_point, 4, 1, f) != 1) exit(1);
            t->h = hwc[0]; t->w = hwc[1]; t->c = hwc[2];
            int8_t *d = malloc((size_t)t->h * t->w * t->c);
            if (fread(d, 1, (size_t)t->h * t->w * t->c, f) != (size_t)t->h * t->w * t->c) exit(1);
            t->data = d;
        }
    fclose(f);
}

static const int STRIDES[3] = DET_STRIDES_INIT;   /* tu models/model_meta.h cua model dang nhung */

static int run_det(int k, float conf, float iou, det_t *out, const det_post_t *post)
{
    return dfl_decode_nms(imgs[k].t, STRIDES, DET_REG_MAX, DET_PAD_TOP, 320, 240, conf, iou, out, DET_MAX_BOXES, &work, post);
}

/* So n box doc tu file voi ket qua C (m box); cap nhat lech lon nhat. Tra 1 neu trung. */
static int so_box(FILE *f, char *line, int linesz, const det_t *d, int m, int n, float *max_dscore, float *max_dxy)
{
    int ok = m == n;
    for (int i = 0; i < n; i++) {
        int c;
        float s, x1, y1, x2, y2;
        if (!fgets(line, linesz, f) || sscanf(line, "%d %f %f %f %f %f", &c, &s, &x1, &y1, &x2, &y2) != 6) exit(1);
        if (i >= m) continue;
        float ds = fabsf(d[i].score - s), dxy = fmaxf(fmaxf(fabsf(d[i].x1 - x1), fabsf(d[i].y1 - y1)),
                                                     fmaxf(fabsf(d[i].x2 - x2), fabsf(d[i].y2 - y2)));
        if (ds > *max_dscore) *max_dscore = ds;
        if (dxy > *max_dxy) *max_dxy = dxy;
        ok &= d[i].cls == c && ds < 1e-5f && dxy < 1e-2f;
    }
    return ok;
}

/* det_ref_post.txt (viec 4): moi truong hop "k conf iou iou_xcls min_area c0..c6 n" + n dong box (Python hau_xu_ly.loc_c) */
static void test_det_post(const char *dir)
{
    char path[512], line[256];
    snprintf(path, sizeof path, "%s/det_ref_post.txt", dir);
    FILE *f = fopen(path, "r");
    if (!f) { printf("thieu %s\n", path); fails++; return; }
    int cases = 0, bad = 0, nbox = 0;
    float max_dscore = 0, max_dxy = 0;
    while (fgets(line, sizeof line, f)) {
        int k, n;
        float conf, iou;
        det_post_t post;
        float *c = post.conf_cls;
        if (sscanf(line, "%d %f %f %f %f %f %f %f %f %f %f %f %d", &k, &conf, &iou, &post.iou_xcls, &post.min_area,
                   &c[0], &c[1], &c[2], &c[3], &c[4], &c[5], &c[6], &n) != 13) continue;
        det_t d[DET_MAX_BOXES];
        int m = run_det(k, conf, iou, d, &post);
        int ok = so_box(f, line, sizeof line, d, m, n, &max_dscore, &max_dxy);
        nbox += n;
        if (!ok && bad++ < 10) printf("  DET+NUT khac: anh %d conf %.2f iou %.2f xcls %.2f area %.4f: C %d box, Py %d box\n", k, conf,
                                      iou, post.iou_xcls, post.min_area, m, n);
        cases++;
    }
    fclose(f);
    printf("det_ref_post.txt: %d/%d truong hop trung (%d box) | lech diem toi da %.2e, lech toa do toi da %.2e px\n",
           cases - bad, cases, nbox, max_dscore, max_dxy);
    fails += bad;
}

static void test_det(const char *dir)
{
    char path[512], line[256];
    snprintf(path, sizeof path, "%s/det_ref.txt", dir);
    FILE *f = fopen(path, "r");
    if (!f) { printf("thieu %s\n", path); fails++; return; }
    int cases = 0, bad = 0, nbox = 0;
    float max_dscore = 0, max_dxy = 0;
    while (fgets(line, sizeof line, f)) {
        int k, n;
        float conf, iou;
        if (sscanf(line, "%d %f %f %d", &k, &conf, &iou, &n) != 4) continue;
        det_t d[DET_MAX_BOXES];
        int m = run_det(k, conf, iou, d, NULL), ok = m == n;
        for (int i = 0; i < n; i++) {
            int c;
            float s, x1, y1, x2, y2;
            if (!fgets(line, sizeof line, f) || sscanf(line, "%d %f %f %f %f %f", &c, &s, &x1, &y1, &x2, &y2) != 6) exit(1);
            if (i >= m) continue;
            float ds = fabsf(d[i].score - s), dxy = fmaxf(fmaxf(fabsf(d[i].x1 - x1), fabsf(d[i].y1 - y1)),
                                                         fmaxf(fabsf(d[i].x2 - x2), fabsf(d[i].y2 - y2)));
            if (ds > max_dscore) max_dscore = ds;
            if (dxy > max_dxy) max_dxy = dxy;
            ok &= d[i].cls == c && ds < 1e-5f && dxy < 1e-2f;
        }
        nbox += n;
        if (!ok && bad++ < 10) printf("  DET khac: anh %d conf %.2f iou %.2f: C %d box, Py %d box\n", k, conf, iou, m, n);
        cases++;
    }
    fclose(f);
    printf("det_ref.txt: %d/%d truong hop trung (%d box) | lech diem toi da %.2e, lech toa do toi da %.2e px\n",
           cases - bad, cases, nbox, max_dscore, max_dxy);
    fails += bad;
}

static void test_answers(const char *dir)
{
    char path[512], line[2048];
    snprintf(path, sizeof path, "%s/answers.tsv", dir);
    FILE *f = fopen(path, "rb");
    if (!f) { printf("thieu %s\n", path); fails++; return; }
    int n = 0, bad = 0;
    while (fgets(line, sizeof line, f)) {
        chomp(line);
        char *s = line, *ks = next_field(&s), *is = next_field(&s), *q = next_field(&s), *exp = next_field(&s);
        det_t d[DET_MAX_BOXES];
        static const det_post_t ans_post = {ANSWER_CONF_CLASS, ANSWER_IOU_XCLS, ANSWER_MIN_AREA};
        int m = run_det(atoi(ks), ANSWER_CONF, ANSWER_IOU, d, &ans_post);
        question_t qq;
        question_parse(q, SEQ, &qq);
        char ans[256];
        make_answer(atoi(is), &qq, d, m, 320, ans, sizeof ans);
        if (strcmp(ans, exp) && bad++ < 10) printf("  ANSWER khac: anh %s %s [%s]: C [%s] Py [%s]\n", ks, INTENT_NAMES[atoi(is)], q, ans, exp);
        n++;
    }
    fclose(f);
    printf("answers.tsv: %d/%d dap an trung Python\n", n - bad, n);
    fails += bad;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "test/golden";
    test_text(dir);
    test_latin1();
    load_det(dir);
    test_det(dir);
    test_det_post(dir);
    test_answers(dir);
    printf(fails ? "THAT BAI: %d loi\n" : "DAT: C trung Python\n", fails);
    return fails != 0;
}
