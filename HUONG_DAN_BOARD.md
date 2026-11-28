# Hướng dẫn dùng board ESP32-S3 + camera OV7670 (từ lúc cắm board đến lúc có ảnh thật để gán nhãn)

Mọi lệnh dưới đây gõ trong **Git Bash** mở ở thư mục `D:\Edge_Ai_26`: chuột phải vào thư mục → *Open Git Bash here*, hoặc trong
VS Code: *Terminal → New Terminal* rồi chọn *Git Bash*. Phần nào không chắc thì cứ cắm board rồi gọi tôi; tôi nạp, đọc log và chạy
script được, bạn chỉ cần làm phần tay (nối dây, cắm cáp, bấm nút, bày vật).

## 0. Hai địa chỉ cần phân biệt

| Địa chỉ | Là gì | Mở khi nào |
|---|---|---|
| `http://192.168.4.1/` | **Trang web do board phát** (hỏi đáp, xem camera). Board là một máy riêng, có địa chỉ riêng | Laptop đang nối WiFi `ESP32S3-INFER` của board |
| `http://192.168.4.1:81/stream` | Hình camera trực tiếp | như trên |
| `http://localhost:8080` | **Label Studio chạy trên laptop** (gán nhãn). `localhost` = chính laptop | Sau khi bấm `chungket\gan_nhan\chay_label_studio.bat`. Dùng được cả khi đang nối WiFi board |

Board **không** nằm ở `localhost`. Gõ `localhost` để mở trang của board sẽ không ra gì.

## 1. Nối camera OV7670 vào ESP32-S3 (tháo USB khi nối dây)

| OV7670 | ESP32-S3 | | OV7670 | ESP32-S3 |
|---|---|---|---|---|
| 3.3V | 3V3 | | D0 | GPIO4 |
| GND | GND | | D1 | GPIO5 |
| SDA | GPIO16 | | D2 | GPIO6 |
| SCL | GPIO17 | | D3 | GPIO7 |
| XCLK | GPIO12 | | D4 | GPIO8 |
| PCLK | GPIO13 | | D5 | GPIO9 |
| HREF | GPIO15 | | D6 | GPIO10 |
| VSYNC | GPIO14 | | D7 | GPIO11 |
| RST | **3.3V** (nối cứng) | | PWDN | **GND** (nối cứng) |

- Bảng này là của BTC (README firmware). Nếu kit BTC phát ngày 23/11 có sơ đồ khác thì theo kit và báo tôi.
- Dây càng ngắn càng tốt. Cấp 3.3V, **không** cấp 5V cho camera.

## 2. Cắm USB và tìm cổng COM

1. Dùng cáp USB **có truyền dữ liệu** (cáp chỉ sạc không nạp được). Board có 2 cổng USB-C thì cắm cổng nào cũng được (log ra cả hai),
   ưu tiên cổng ghi **UART/COM**.
2. Tìm số cổng: mở *Device Manager* (chuột phải nút Start) → *Ports (COM & LPT)* → thấy dòng kiểu `USB-SERIAL CH340 (COM5)`,
   `USB Serial Device (COM5)` hoặc `USB JTAG/serial debug unit (COM5)`. Ghi lại `COM5` (số của bạn có thể khác).
   Hoặc gõ lệnh (liệt kê cổng):
   ```
   D:/Espressif/tools/python_env/idf5.5_py3.11_env/Scripts/python.exe -X utf8 tools/_chungket/serial_log.py
   ```
3. Không thấy cổng nào: thử cáp khác, cổng USB-C còn lại của board; board dùng chip CH340/CH343 thì cài driver WCH CH34x rồi cắm lại.

## 3. Nạp firmware của đội

```
bash tools/_chungket/nap_bin.sh s42 COM5
```
- Nạp bản đã build sẵn (`chungket/bin/s42/`, không cần build), rồi tự đọc log khởi động 25 giây. Thay `COM5` bằng cổng của bạn.
- Báo lỗi *Failed to connect*: **giữ nút BOOT**, bấm-thả nút **RST** (hoặc EN), **thả BOOT**, chạy lại lệnh. Đóng mọi chương trình khác
  đang mở cổng COM (Arduino IDE, PuTTY, cửa sổ serial monitor).
- Log khởi động đúng có các dòng:
  ```
  infer: detection OK | arena ...
  infer: textcnn OK | arena ...
  infer: vocab ... | input det 240x320 (model tu dem 8 hang)
  ==> Che do AP: ket noi WiFi "ESP32S3-INFER" (pass "12345678") roi mo http://192.168.4.1/
  Camera stream: http://<ip>:81/stream
  ```
- Thấy `Khong co camera` thay vì `Camera stream`: kiểm lại dây SDA/SCL/XCLK và nguồn 3.3V (rút USB khi sửa dây). Nhiều dòng
  `I2C transaction unexpected nack` lúc khởi động là **bình thường** (driver dò các loại cảm biến).
- Bản A1bc (để đo thời gian, ngày 20/11): `bash tools/_chungket/nap_bin.sh A1bc COM5`. Log lưu trong `chungket/logs/`.

## 4. Nối WiFi của board và mở trang web

1. Trên laptop, chọn WiFi **`ESP32S3-INFER`**, mật khẩu **`12345678`**. Trong lúc nối, laptop **mất Internet** (bình thường: WiFi này chỉ
   nối tới board). Muốn vừa có board vừa có Internet: cắm thêm dây mạng / chia sẻ mạng từ điện thoại qua USB, hoặc báo tôi chuyển board
   sang dùng WiFi nhà (cần tên + mật khẩu WiFi; bạn tự điền vào file, tôi build lại; khi đó board có địa chỉ khác, in trong log).
2. Mở trình duyệt, gõ đủ **`http://192.168.4.1/`** (có `http://`; trình duyệt tự đổi sang `https://` thì gõ lại). Trên trang:
   - Bấm **Stream** để xem camera trực tiếp (**Stop** để tắt).
   - Gõ câu hỏi (có dấu hay không đều được) → bấm **Hỏi camera**: board chụp 1 khung, trả lời đúng như lúc thi (`/ask`), trang hiện
     khung hình đã dùng kèm các khung vật, vạch chia trái/giữa/phải, đáp án và thời gian.
3. Xem nhanh: camera trực tiếp `http://192.168.4.1:81/stream`; thông tin model + bộ nhớ `http://192.168.4.1/info`.
4. Thử 20 câu hỏi tự động (đo thời gian, kiểm định dạng đáp án):
   ```
   python -X utf8 tools/_chungket/ask_bench.py http://192.168.4.1 --n 20
   ```
5. Hình camera tạm dừng trong lúc board trả lời một câu hỏi (để suy luận nhanh hơn) rồi chạy lại: bình thường.

## 5. Chụp ảnh thực tế để train

### 5.1 Dựng chỗ chụp (làm một lần, rồi **không xê dịch**)
- Gắn camera lên giá cố định nhìn xuống mặt bàn (giống lúc thi, theo câu trả lời của BTC về điều kiện camera nếu có). Ghi lại độ cao,
  góc nghiêng; chụp 1 ảnh điện thoại thường cảnh bố trí.
- Mở `http://192.168.4.1:81/stream` để canh khung hình: mặt bàn chiếm gần hết khung, vật cỡ 3–10 cm trông vừa phải (không quá bé).
- Đèn: chuẩn bị 2 kiểu sáng (đèn trần / đèn bàn, hoặc sáng / hơi tối). Tránh nắng chiếu thẳng.

### 5.2 Lệnh chụp
```
python -X utf8 tools/_chungket/capture.py http://192.168.4.1 chungket/data --session dot1_buoi1
```
- **Enter** = chụp 1 ảnh. Gõ ghi chú rồi Enter = chụp kèm ghi chú (vd. `2 chai trai, coc giua`). Gõ **q** rồi Enter = thoát.
- Chụp tự động: thêm `--count 30 --interval 4` (30 ảnh, mỗi ảnh cách 4 giây; bạn đổi cách bày giữa các lần chụp).
- Ảnh lưu PNG 320×240 nguyên gốc, đúng khung model nhìn thấy: `chungket/data/dot1_buoi1/dot1_buoi1_0001.png`, kèm `capture_log.csv`.
- Nút **Chụp RGB (PNG)** trên trang web cũng lưu đúng khung gốc (vào thư mục Downloads), tiện khi cần 1 ảnh lẻ. Chụp theo buổi để
  train thì dùng `capture.py` (tự đặt tên theo buổi, ghi nhật ký, không lẫn ảnh giữa các buổi).

### 5.3 Đặt tên buổi (quan trọng: train/val chia theo buổi)
| Buổi | Khi nào | Dùng để |
|---|---|---|
| `dot1_buoi1`, `dot1_buoi2` | 21–22/11, vật tự kiếm, mỗi buổi một kiểu nền/ánh sáng | train (đợt 1) |
| `btc_buoi1`, `btc_buoi2` | 23/11, mẫu vật BTC | train |
| `giu_rieng_buoi1` | 23/11, **buổi khác** (đổi giờ, đổi cách bày), có mẫu BTC | **chỉ để chấm cuối**, không train, không chọn ngưỡng |
| `dot2_buoi1` | 25/11, nhắm vào lỗi model v1 | train (đợt 2) |

Một buổi = một lần dựng (cùng nền, cùng đèn). Đổi nền hoặc đèn → đặt tên buổi mới.
**Chia train / val camera theo nhóm, không theo từng ảnh (19/11):** val camera = vài buổi trọn vẹn (hoặc trọn một lần bày bàn); ảnh
gần giống nhau không được nằm cả hai bên. Mỗi lần bày lại bàn, gõ ghi chú bắt đầu bằng `#bay` (vd. `#bay3 2 chai trai`) để tôi gom nhóm.

### 5.4 Chụp gì (mỗi buổi 50–80 ảnh)
- Mỗi ảnh 0–6 vật, đủ 7 lớp qua cả buổi; **mỗi lớp ≥ 60 lần xuất hiện** tính trên toàn đợt 1.
- Vật ở **bên trái / giữa / bên phải** (câu LOCATION chia khung làm 3 phần), có ảnh nhiều vật cùng lớp (câu COUNT).
- Vật **sát nhau**, **che một phần** nhau; vật ở mép khung.
- Khoảng **15–20% số ảnh không có vật nào thuộc 7 lớp** (ảnh âm): bàn trống, đồ khác (bút, kéo, cục sạc, dây, bảng mạch, khăn giấy,
  chìa khóa, ví), **vật màu đỏ / bề mặt bóng** (hay bị nhận là `toy_car`), **không bày hộp nhựa đựng đồ ăn** cho tới khi BTC trả lời nó có tính là `box` không (thể lệ: box = "gần hình hộp chữ nhật").
- Chai nhựa trong (đầy và vơi), sổ lò xo, chuột đen và trắng: hay bị sót trên ảnh mẫu → chụp nhiều.
  Ảnh mẫu ngày 18/11 cho thấy model báo nhầm đúng những đồ này.
- Đổi hướng vật: điện thoại úp/ngửa/dựng, xe quay nhiều hướng, chai đứng/nằm, sách mở/đóng.
- Xem lại vài ảnh sau mỗi buổi (mở thư mục, bấm đúp ảnh PNG): rõ, không bị mờ, không bị ám màu lạ.

## 6. Gán nhãn

1. Bấm đúp `chungket\gan_nhan\chay_label_studio.bat` → `http://localhost:8080` → đăng nhập `doi@edgeai.local` / `edgeai2026`.
2. Đưa ảnh của một buổi vào dự án (Label Studio phải đang chạy):
   ```
   python -X utf8 tools/_chungket/ls_tao_du_an.py dot1 chungket/data/dot1_buoi1
   ```
   Tập giữ riêng để dự án riêng: `python -X utf8 tools/_chungket/ls_tao_du_an.py giu_rieng chungket/data/giu_rieng_buoi1`.
3. Gán theo `chungket/gan_nhan/HUONG_DAN_GAN_NHAN.md` (phím 1–7 chọn lớp, kéo khung, Ctrl+Enter để lưu ảnh).
4. Xong buổi nào báo tôi xuất buổi đó (tôi chạy `ls_xuat_yolo.py` và kiểm nhãn).

## 7. Việc tôi làm khi board đã chạy (bạn chỉ cần để board cắm và nối WiFi)

| Việc | Lệnh (tham khảo) |
|---|---|
| So kết quả board với laptop trên 200 ảnh val (cổng G2) | `python -X utf8 tools/_chungket/send_run.py http://192.168.4.1 chungket/models/s42/det_int8_240.tflite chungket/models/s42/export_240.json 200` |
| Đo 100 lượt `/ask` (thời gian trung bình / lâu nhất, không treo) | `python -X utf8 tools/_chungket/ask_bench.py http://192.168.4.1 --n 100 --out chungket/logs/ask_s42.csv` |
| **Đo A/B tốc độ (firmware 19/11, không cần nạp lại):** esp-nn 2 nhân, trọng số trong PSRAM — 4 tổ hợp, mỗi tổ hợp 30 lượt | `ask_bench.py http://192.168.4.1 --n 30 --cfg dual=0,wpsram=0` rồi `dual=1,wpsram=0`, `dual=0,wpsram=1`, `dual=1,wpsram=1`; tổ hợp nhanh nhất: chạy lại `send_run.py` (phải trùng từng byte), rồi đặt `BOOT_DUAL_CORE` / `BOOT_WEIGHTS_PSRAM` trong `model_config.h` |
| Kiểm JSON có tiếng Việt dạng escape (\u1ea1...), như `requests.post(json=...)` của giám khảo | `ask_bench.py http://192.168.4.1 --n 12 --ascii` |
| Đổi sang A1bc rồi đo lại | `bash tools/_chungket/nap_bin.sh A1bc COM5`, rồi 2 lệnh trên với `A1bc` |
| Đọc log lúc chạy | `D:/Espressif/tools/python_env/idf5.5_py3.11_env/Scripts/python.exe -X utf8 tools/_chungket/serial_log.py COM5 --seconds 30` |

## 8. Lỗi thường gặp

| Hiện tượng | Cách xử lý |
|---|---|
| Không thấy cổng COM | Đổi cáp (cáp dữ liệu), đổi cổng USB-C của board, cài driver CH34x |
| `Failed to connect to ESP32-S3` | Giữ BOOT, bấm-thả RST, thả BOOT, nạp lại; đóng chương trình khác đang mở cổng COM |
| Không vào được `http://192.168.4.1/` | Kiểm laptop đang nối WiFi `ESP32S3-INFER`; gõ đủ `http://`; tắt VPN; xem log có dòng "Che do AP" chưa |
| Log `Khong co camera` | Rút USB, kiểm dây SDA/SCL/XCLK/PCLK, nguồn 3.3V, RST lên 3.3V, PWDN xuống GND |
| Hình camera nhiễu sọc / chập chờn | Dây quá dài hoặc lỏng: rút ngắn, cắm chặt; báo tôi giảm XCLK |
| `capture.py` báo hết thời gian chờ | Đưa laptop lại gần board; chờ board trả lời xong câu hỏi đang chạy rồi chụp lại |
| Laptop mất Internet | Bình thường khi nối WiFi board (mục 4.1) |
| Board khởi động lại liên tục | Chụp lại log (`serial_log.py`) gửi tôi; thử cáp/cổng USB khác (thiếu nguồn) |

## 9. Gửi lại cho tôi sau buổi đầu
- Số cổng COM, log khởi động (file mới nhất trong `chungket/logs/`), ảnh chụp cách bố trí camera + đèn.
- Thời gian một lượt hỏi (trang web hiện ms, hoặc kết quả `ask_bench.py`).
- Tên các buổi đã chụp và số ảnh mỗi buổi.
