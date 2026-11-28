# Firmware chung kết của đội (sửa từ baseline BTC `b06f12e4`)

README gốc của BTC (`README.md`) giữ nguyên để đối chiếu. File này ghi phần đội đã đổi. Cập nhật 17/11/2026.

## Khác baseline

| | Baseline BTC | Bản của đội |
|---|---|---|
| Detector | lưới 15×20, 1 đầu ra | R2 (YOLO thu nhỏ, 182.321 tham số), 6 đầu ra DFL; input `1×240×320×3`, model tự đệm 8 hàng (PADV2) |
| TextCNN | 32 token, chuẩn hóa ASCII | Vh_c64, 24 token; tên vật → `obj` trước khi tra từ điển (đúng như lúc train) |
| Câu hỏi | trình duyệt bỏ dấu | firmware tự bỏ dấu UTF-8 (`text_norm.c`), C trùng Python 21.710/21.710 câu mẫu |
| API | `POST /run` (ảnh tải lên) | thêm **`POST /ask`** đúng thể lệ VI.1, `GET /capture.rgb`, `/last`, `/last.rgb`, `/info`; `/run?raw=1` |
| Phân vùng | `single app large` 1,5 MB | `partitions.csv`: app 3 MB, flash vẫn khai 4 MB |
| Bỏ | `logic.c/.h`, `test/test_logic.c` | thay bằng `text_norm.c`, `detect_dfl.c`, `answer.c`, `test/test_chungket.c` |

## API

| Lệnh | Vào | Ra |
|---|---|---|
| `POST /ask` | JSON UTF-8 `{"q": "Có bao nhiêu chai?"}` | `{"answer": "2"}`. `?debug=1` trả thêm intent, lớp/vùng trích được, box, thời gian |
| `GET /last` · `GET /last.rgb` | – | chi tiết lượt `/ask` gần nhất · frame RGB888 320×240 mà model đã dùng |
| `GET /capture.rgb` | – | chụp 1 frame mới, RGB888 320×240 (230.400 byte), cùng hàm đổi màu với lúc suy luận |
| `POST /run` | 230.400 byte RGB888 [+ câu hỏi UTF-8]; `?conf=&iou=` | JSON box (pixel), intent, đáp án. `?raw=1`: 6 đầu ra int8 nối tiếp |
| `GET /info` | – | sha256 2 model, arena, ngưỡng, bộ nhớ còn trống |

Đáp án theo bảng VI.3: COUNT số nguyên; EXIST `Co`/`Khong`; LIST `2 bottle, 1 cup` (xếp theo `class_id`) hoặc `Khong co`;
LOCATION `ben trai`/`o giua`/`ben phai` theo tâm box điểm cao nhất (chia 3 phần đều bề ngang); OOS `OOS`.
Chưa có quy định của BTC (đang tạm chọn): LOCATION khi không thấy vật → `Khong co`; câu nhiều lớp: COUNT cộng các lớp, EXIST `Co` khi mọi lớp đều có.
Câu OOS trả lời ngay, không chụp ảnh.

## Build, test, nạp

```
# 1. Sinh model C (khi đổi model) — xem main/models/README.md
# 2. Test host (gcc), phải in "DAT":
gcc -O2 -Wall -Wextra -I main -I main/models test/test_chungket.c main/text_norm.c main/detect_dfl.c main/answer.c \
    -x c main/models/vocab.cc main/models/phrases.cc -lm -o test/test_chungket.exe && ./test/test_chungket.exe test/golden
# 3. Build (ESP-IDF 5.5.0, Git Bash):
cmd //c "D:\Espressif\idf.bat D:\Edge_Ai_26\chungket\firmware build"
# 4. Nạp + đọc log khởi động (ở D:\Edge_Ai_26):
bash tools/_chungket/flash.sh COM5
```

## Đổi detector: s42 (R2) ↔ A1bc (P2P4) — 18/11

Phần C đọc mọi thông số detector từ `main/models/model_meta.h` (`DET_REG_MAX`, `DET_STRIDES_INIT`, `DET_NUM_ANCHORS`, thứ tự + lượng tử
hóa 6 đầu ra), nên một mã nguồn chạy được cả hai model (đều 3 tầng, 6 đầu ra):

| | s42 (R2) | A1bc (P2P4) |
|---|---|---|
| stride / reg_max / số anchor | 8, 16, 32 / 4 / 1.680 | 4, 8, 16 / 6 / 6.720 |
| Arena TFLM đo trên laptop | 715.152 B | 943.392 B |
| Bộ đệm giải mã (PSRAM) | ~121 KB | ~484 KB |
| Test host | DAT | DAT |

```
bash tools/_chungket/chon_model.sh s42      # hoặc A1bc: sinh lại main/models/*, test/golden, chạy test host (phải "DAT")
cmd //c "D:\Espressif\idf.bat D:\Edge_Ai_26\chungket\firmware build"
bash tools/_chungket/nap_bin.sh s42 COM5    # nạp bản build sẵn trong chungket/bin/<tên>/ (không build lại)
```
Mặc định trong git là **s42**. Sau khi thử A1bc, chạy lại `chon_model.sh s42` để `git status` sạch.

Kiểm model bằng TFLM thật trên laptop (chưa cần board): `bash tools/_chungket/tflm_host/build.sh` rồi
`python -X utf8 tools/_chungket/tflm_host_check.py ...`. TFLM 1.4.3 cho đầu ra trùng từng byte với TFLite **BUILTIN_REF**,
nên mọi phép đo dành cho board phải dùng kernel tham chiếu, không dùng kernel tối ưu mặc định của TFLite.

Script PC (thư mục `tools/_chungket/`): `send_run.py` (ảnh val qua `/run?raw=1`, so byte + mAP), `ask_bench.py` (bộ câu hỏi qua `/ask`,
đo thời gian, kiểm định dạng, chấm), `capture.py` (thu ảnh theo buổi), `serial_log.py` (đọc log serial có thời hạn),
`fake_board.py` (board giả cùng API, để thử script khi chưa có board).
