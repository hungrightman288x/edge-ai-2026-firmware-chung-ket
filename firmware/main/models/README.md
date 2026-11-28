# Model + từ điển (mảng C, TỰ SINH — không sửa tay)

Sinh bằng `tools/_chungket/export_c.py` (chạy ở thư mục gốc `D:\Edge_Ai_26`):

```
python -X utf8 tools/_chungket/export_c.py chungket/models/s42/det_int8_240.tflite chungket/models/s42/export_240.json ^
    chungket/models/intent_chon/intent_int8.tflite chungket/models/intent_chon/intent_vocab.json ^
    chungket/firmware/main/models
```
(Thường chạy qua `bash tools/_chungket/chon_model.sh s42|A1bc`. `chungket/models/intent_chon/` = TextCNN đang dùng, xem `NGUON.txt`:
từ 19/11 là bản I.1 lần 2 (câu kiểu chung kết); bản vòng loại ở `vongloai/NOP_BAI_CUOI_v3/intent/`.)

| File | Nội dung |
|---|---|
| `det_model.cc/.h` | Detector R2 INT8, input `1×240×320×3` (model tự đệm 8 hàng giá trị 114 bằng PADV2), 6 đầu ra DFL |
| `textcnn_model.cc/.h` | TextCNN Vh_c64 INT8 (I.1 lần 2: thêm câu kiểu chung kết), input int32 `1×24`, output int8 `1×5` |
| `vocab.cc/.h` | từ điển TextCNN: `vocab[k]` có id `k+2` (0 = đệm, 1 = từ lạ), đúng `intent_vocab.json` |
| `phrases.cc/.h` | cụm tên vật (thứ tự thử = regex Python, dài trước) + lớp; cặp từ chỉ vùng; bảng bỏ dấu sinh từ `clean_text` Python |
| `model_meta.h` | kích thước input, số hàng đệm, thứ tự + lượng tử hóa 6 đầu ra, stride, reg_max, sha256 hai model |

Đổi model (vd. bản fine-tune ở GĐ4): xuất lại bằng `tools/_chungket/export_240.py`, chạy lại `export_c.py`,
rồi chạy lại test host (`test/test_chungket.c`, dữ liệu mẫu từ `tools/_chungket/make_golden.py`) trước khi `idf.py build`.
