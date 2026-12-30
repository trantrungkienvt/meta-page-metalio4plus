## Meta Page 2.3.0-beta.9

- **Tối ưu tốc độ mở máy từ Deep Sleep xuống còn ~1.4 – 1.5 giây (cắt giảm ~800 – 1000 ms so với `beta.8`):**
  - **Sửa lỗi tự xóa RTC Book Identity Cache khi vào ngủ (`prepare_sleep()`):** Giữ lại cache nhận diện sách trong RTC RAM qua giấc ngủ sâu để khi tỉnh dậy bỏ qua hoàn toàn bước băm SHA-256 lại file EPUB (`hash=0` thay vì `hash=1`, tiết kiệm **~600 – 800 ms** ở bước `open`, vẫn kiểm tra `size`/`mtime`/`inode` và xóa cache ngay khi cắm USB, truyền Wi-Fi, xóa sách hoặc rút thẻ).
  - **Kích hoạt GC16 rút gọn 32 phase cho khung hình đầu tiên sau Deep Sleep:** Sửa điều kiện `first_deep_wake_frame` để áp dụng waveform `GC16` 32 phase ngay sau `epd_clear()` dù khung đầu yêu cầu làm sạch toàn phần (`full_clean`), tiết kiệm thêm **~200 ms** ở bước `draw` (`~925 ms` → `~720 ms`) mà trang sách đầu vẫn sạch hoàn toàn không bóng mờ.
