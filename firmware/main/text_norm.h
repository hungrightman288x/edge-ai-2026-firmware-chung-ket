/* Xu ly cau hoi (thuan C, test duoc tren may host). Tham chieu Python: tools/_chungket/answer_ref.py */
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TXT_MAX_CLEAN 600   /* do dai toi da cau da lam sach (cau hoi <= 512 byte) */
#define TXT_MAX_ASKED 7

typedef struct {
    char clean[TXT_MAX_CLEAN];   /* chu thuong, bo dau, chi a-z0-9, cac tu cach 1 dau cach */
    int32_t ids[32];             /* token id cho TextCNN (dung seq_len phan tu dau) */
    int asked[TXT_MAX_ASKED];    /* lop duoc hoi, theo thu tu xuat hien, khong trung */
    int n_asked;
    int region;                  /* -1 khong co, 0 trai, 1 giua, 2 phai */
} question_t;

/* utf8 -> clean (= clean_text cua pipeline: lower -> bo dau -> [a-z0-9]+ noi bang 1 dau cach) */
void text_clean(const char *utf8, char *out, size_t sz);

/* Lam sach + token id (cum ten vat -> "obj", id theo vocab, cat/dem 0 den seq_len) + lop duoc hoi + vung */
void question_parse(const char *utf8, int seq_len, question_t *q);

#ifdef __cplusplus
}
#endif
