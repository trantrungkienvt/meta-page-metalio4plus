## Meta Page 2.3.0-beta.2

- **Tối ưu tốc độ lật trang toàn diện (Gói A — giảm ~120–190 ms tổng độ trễ, giữ nguyên 100% chất lượng chữ & an toàn nắng):**
  - **Nhấn-là-lật (Trigger-on-Press):** Phím cứng `Vol+`/`Vol-` và 2 phím cảm ứng viền dưới khi đang đọc sách kích hoạt lật trang ngay lúc nhấn xuống (không chờ nhả tay, tiết kiệm ~70–110 ms), giảm debounce nút cứng xuống 15 ms.
  - **Chạy song song nạp nguồn TPS65185 (Overlap):** Khởi động mạch nâng áp HV ngầm trong lúc CPU xoay ảnh & tính diff, ẩn ~15–22 ms chờ nguồn; vẫn ngắt cao áp ở 0 ms khi dừng đọc ngoài nắng.
  - **Gộp xoay ảnh + LUT 1-Pass:** Xóa bỏ bước sao chép `dark_canvas` 415 KB và quét `region_unchanged` thừa trên nền sáng (tiết kiệm ~12–20 ms & 415 KB PSRAM).
  - **Bỏ quét `leading_skip` 831 KB thừa** trên `Gray4`, `DU17`, `short_du` (tiết kiệm ~10–15 ms).
  - **Cache nhiệt độ màn hình 60 giây** (bỏ poll ADC I²C trên từng trang, tiết kiệm ~5–15 ms).
  - **Hạ `prefill` xuống 64 dòng** + cắt I²C `probe/REVID` lặp lại & hạ `WAKEUP_DELAY` xuống 2 ms (tiết kiệm ~6–10 ms).
  - **Giữ nguồn HV khi lật liên tiếp:** Chỉ giữ qua trang kế khi đã có lệnh lật trang xếp hàng sẵn (~30 ms nhanh hơn khi lật nhanh nhiều trang); tự ngắt ngay khi rảnh.
