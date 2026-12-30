## Meta Page 2.3.0-beta.5

- **Sửa dứt điểm đọc VCOM (Bluetooth slot `470` + tự đo TPS65185 Kick-Back) & 0 ms chặn khởi động:**
  - **Không bao giờ chặn boot / wake Deep Sleep:** Đọc VCOM tức thì từ **RTC RAM → NVS (`< 1 ms`)**. Nếu máy chưa từng kiểm tra slot `470`, chỉ chạy ngầm 1 lần duy nhất ở background lúc cold boot (học kiến trúc TreaderOS + CloudZao), loại bỏ hoàn toàn **~3 giây chết oan** mỗi lần wake Deep Sleep trên các máy không có slot `470`.
  - **Chuẩn hóa bắt tay BT slot `470`:** Chờ `700 ms` ổn định nguồn P14, chờ đúng `"SET MODE 1"` (`1000 ms`), hỏi phiên bản chip BT (`AT+GVER=1`), timeout `1800 ms` cho `AT+RDATA=470` và thoát ngay khi gặp `AT ERROR`.
  - **Sửa trình tự tự đo TPS65185 Kick-Back chuẩn datasheet TI & FreeInk SDK:** Bật nguồn đầy đủ (`epd_poweron`) trước khi bật `HiZ + AVG8`, quét liên tục khung `NULL` (tối đa 120 khung, tự dừng ngay khi chốt `ACQC`/`ACQ=0`), và hiển thị rõ chẩn đoán cả chip BT lẫn TPS65185 ngay trên mục *Panel VCOM*.
- **Tăng tốc mở máy từ Deep Sleep v2 (RTC RAM Book Identity Cache + Log đo kiểm từng bước):**
  - **Cache mã nhận diện sách (`book_id` / `partial_md5` / `st_size` / `st_mtime`) vào RTC RAM** (có checksum FNV-1a, tự vô hiệu hóa khi gắn USB hoặc đổi file) để bỏ qua hoàn toàn bước đọc & hash SHA-256 100% file sách mỗi khi wake từ Deep Sleep (**tiết kiệm thêm ~1.5–3.5 giây** trên sách dung lượng lớn).
  - **Ghi log thời gian từng giai đoạn (`BOOT` & `WAKE_TIMING`) theo mili-giây** vào `/sdcard/MetaPage/sleep_diag.log` (`up / epd / vcom / sd / app_init / open / draw / hash`).
