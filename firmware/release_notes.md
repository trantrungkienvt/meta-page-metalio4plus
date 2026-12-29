## Meta Page 2.3.0-beta.1

- **Nâng cấp toàn diện 4 chế độ lật trang E-Ink (tổng hợp KiikoRead 0.6.0 & CloudZao v2.0.93):**
  - **Balanced + Anti-aliasing ON:** Giữ 32 phase `GL16` mượt, thêm bỏ tẩy `0→0` giúp chữ đen sâu không nhấp nháy.
  - **Fast + Anti-aliasing ON:** Bảng mới **4-Gray 22 phase** (~260 ms, nhanh hơn Balanced ~32% mà vẫn có khử răng cưa mịn; trang có ảnh tự động về 16 mức xám).
  - **Balanced + Anti-aliasing OFF:** Nâng lên **17 phase (`DU14` + 3 phase đẩy trắng nền)** giúp nền giấy trắng bền hơn khi lật liên tục nhiều trang.
  - **Fast + Anti-aliasing OFF:** Dùng **`short_du` 8 phase** (~100 ms) đạt tốc độ lật trang cực đại.
- **Tách ngắt LCD + DMA sang Core 1 (ESP32-S31):** Quét màn hình đều nhịp hơn, giảm khựng khi Wi-Fi/PHY hoạt động trên Core 0 (vẫn ngắt cao áp TPS65185 ở 0 ms chống xạm ngoài nắng).
