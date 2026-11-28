#include "text_norm.h"
#include <string.h>
#include "phrases.h"
#include "vocab.h"

static int is_alnum(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }

/* Doc 1 ma Unicode tu UTF-8; tra ve so byte da doc (>= 1).
 * Chuoi UTF-8 loi (vd. client gui Latin-1/cp1252: "C\xf3") -> doc 1 byte nhu Latin-1 (0xF3 = o sac -> 'o').
 * The le quy dinh UTF-8 nen Python khong co truong hop nay; day chi la lop phong thu. */
static int utf8_next(const unsigned char *s, uint32_t *cp)
{
    if (s[0] < 0x80) { *cp = s[0]; return 1; }
    int n = (s[0] & 0xE0) == 0xC0 ? 2 : (s[0] & 0xF0) == 0xE0 ? 3 : (s[0] & 0xF8) == 0xF0 ? 4 : 0;
    uint32_t v = n ? s[0] & (0x7F >> n) : 0;
    for (int i = 1; i < n && n; i++) {
        if ((s[i] & 0xC0) != 0x80) n = 0;
        else v = (v << 6) | (s[i] & 0x3F);
    }
    if (!n) { *cp = (s[0] == 0xD0 || s[0] == 0xF0) ? 'd' : s[0]; return 1; }   /* 0xD0/0xF0 = D/d gach (cp1258) */
    *cp = v;
    return n;
}

static char vn_to_ascii(uint32_t cp)
{
    int lo = 0, hi = vn_len - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (vn_cp[mid] == cp) return vn_ascii[mid];
        if (vn_cp[mid] < cp) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}

void text_clean(const char *utf8, char *out, size_t sz)
{
    const unsigned char *s = (const unsigned char *)utf8;
    size_t n = 0;
    int in_word = 0;
    while (*s) {
        uint32_t cp;
        s += utf8_next(s, &cp);
        char c = 0;
        if (cp < 0x80) {
            c = (char)cp;
            if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
            if (!is_alnum(c)) c = 0;
        } else if (cp >= 0x300 && cp <= 0x36F) {
            continue;                       /* dau to hop (dang NFD): bo, khong tach tu */
        } else {
            c = vn_to_ascii(cp);            /* ky tu khac ngoai bang -> dau tach tu */
        }
        if (!c) { in_word = 0; continue; }
        if (!in_word && n > 0 && n + 1 < sz) out[n++] = ' ';
        if (n + 1 < sz) out[n++] = c;
        in_word = 1;
    }
    out[n] = 0;
}

/* tu bat dau tai p (p tro vao dau 1 tu cua chuoi clean): do dai tu */
static size_t word_len(const char *p) { return strcspn(p, " "); }

static int32_t vocab_id(const char *w, size_t len)
{
    for (int k = 0; k < vocab_len; k++)
        if (strlen(vocab[k]) == len && !memcmp(vocab[k], w, len)) return k + 2;
    return 1;
}

/* Cum ten vat khop tai vi tri p (dau tu): tra ve chi so cum (thu tu regex) hoac -1 */
static int match_phrase(const char *p)
{
    for (int k = 0; k < phrases_len; k++) {
        size_t len = strlen(phrases[k]);
        if (!strncmp(p, phrases[k], len) && (p[len] == ' ' || p[len] == 0)) return k;
    }
    return -1;
}

void question_parse(const char *utf8, int seq_len, question_t *q)
{
    memset(q, 0, sizeof *q);
    q->region = -1;
    text_clean(utf8, q->clean, sizeof q->clean);
    int nt = 0;
    const char *p = q->clean;
    while (*p) {
        int k = match_phrase(p);
        size_t len;
        int32_t id;
        if (k >= 0) {
            len = strlen(phrases[k]);
            id = vocab_id("obj", 3);
            int c = phrase_class[k], seen = 0;
            for (int i = 0; i < q->n_asked; i++) seen |= q->asked[i] == c;
            if (!seen && q->n_asked < TXT_MAX_ASKED) q->asked[q->n_asked++] = c;
        } else {
            len = word_len(p);
            id = vocab_id(p, len);
        }
        if (nt < seq_len) q->ids[nt++] = id;
        p += len;
        if (*p == ' ') p++;
    }
    /* vung: cap tu lien tiep tren cau da lam sach; dung 1 vung khac nhau moi tinh */
    int found = 0, reg = -1;
    for (const char *a = q->clean; *a;) {
        size_t la = word_len(a);
        const char *b = a + la;
        if (*b != ' ') break;
        b++;
        size_t lb = word_len(b);
        for (int k = 0; k < region_pairs_len; k++)
            if (strlen(region_pairs[k][0]) == la && !memcmp(region_pairs[k][0], a, la) &&
                strlen(region_pairs[k][1]) == lb && !memcmp(region_pairs[k][1], b, lb)) {
                int r = region_of_pair[k];
                if (!(found & (1 << r))) { found |= 1 << r; reg = r; }
            }
        a = b;
    }
    q->region = (found == 1 || found == 2 || found == 4) ? reg : -1;
}
