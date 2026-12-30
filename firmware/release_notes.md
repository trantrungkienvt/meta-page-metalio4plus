## Meta Page 2.3.0-beta.4

- **Tăng tốc khởi động khi mở máy từ Deep Sleep (Mức 1 — cắt ~2.5–4 giây, không ảnh hưởng pin chờ):**
  - **Nhảy thẳng vào sách đang đọc:** Bỏ qua bước quét toàn bộ thư viện sách trên thẻ SD lúc mở lại từ Deep Sleep (chỉ quét khi quay ra Library) và hoãn màn hình "Đang mở sách" để không tốn thêm 1 lần xóa trắng toàn màn hình (~1.5–3s tiết kiệm).
  - **Bootloader & PSRAM wake nhanh:** Bật `BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP`, `BOOTLOADER_LOG_LEVEL_WARN`, tắt `SPIRAM_MEMTEST` (~0.5–0.8s tiết kiệm).
  - **Khởi động cảm ứng FT6336U ngầm & bỏ quét 112 địa chỉ I²C thừa:** Ẩn hoàn toàn 300 ms reset FT6336U song song với mount SD + bỏ `i2c_scan_log()` (~0.5s tiết kiệm).
  - **Khung đầu tiên sau Deep Sleep dùng `GC16` 32 phase** + bỏ chu kỳ bật/tắt TPS65185 thừa lúc boot (~0.24s tiết kiệm).
- **Cân bằng DC Balance (16B/16W & 13B/13W) cho chế độ đọc không nháy:**
  - **Balanced + AA ON (`Text16` 17 phase ≈ 200 ms):** Cân bằng DC lõi chữ về **`0` tuyệt đối (`+16B / -16W`)**, chữ đen sâu hơn, nhanh hơn thêm ~23 ms, giảm lệch DC viền AA gấp 3 lần (≤ -3), giữ 0% nháy trắng.
  - **Fast + AA ON (`Text4` 14 phase ≈ 165 ms):** Cân bằng DC lõi chữ **`0` tuyệt đối (`+13B / -13W`)**, giảm lệch DC viền AA gấp 3 lần.
