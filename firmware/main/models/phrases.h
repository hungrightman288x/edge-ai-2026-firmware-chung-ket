/* TU SINH boi tools/_chungket/export_c.py - khong sua tay */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
extern const char *const phrases[];        /* cum ten vat da lam sach, thu tu thu = thu tu regex (dai truoc) */
extern const uint8_t phrase_class[];        /* lop cua tung cum */
extern const int phrases_len;
extern const char *const region_pairs[][2]; /* cap tu chi vung */
extern const uint8_t region_of_pair[];      /* 0 trai, 1 giua, 2 phai */
extern const int region_pairs_len;
extern const uint16_t vn_cp[];              /* ma Unicode ky tu tieng Viet co dau (thuong + hoa), tang dan */
extern const char vn_ascii[];               /* chu thuong khong dau tuong ung */
extern const int vn_len;
#ifdef __cplusplus
}
#endif
