# Edge AI Challenge 2026 – Lần 2 · Firmware Vòng Chung Kết (ESP32-S3 + OV7670)

- `firmware/` – mã nguồn ESP-IDF v5.5 (target esp32s3), gồm mô hình đã xuất `.cc` trong `firmware/main/models/`
  (detect `ft_v5_s42n_epoch100` INT8 240×320, intent TextCNN INT8).
- `ban_build_da_nap/` – đúng bản .bin đã nạp để thi (`MODEL.txt` = sha256 mô hình nhúng).
- Chế độ thi: WiFi AP `ESP32S3-INFER` / `12345678`, web tại http://192.168.4.1

Build: `cd firmware && idf.py set-target esp32s3 && idf.py build && idf.py -p <COM> flash`
Nạp bản có sẵn: `cd ban_build_da_nap && python -m esptool --chip esp32s3 -p <COM> -b 460800 write_flash @flash_args`
