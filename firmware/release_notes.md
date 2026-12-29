## Meta Page 2.3.0-beta.3

- **Xung lật trang Direct Zero-Blink (hết nháy trắng, chữ mới hiện ngay từ Frame 0):**
  - **Balanced + Anti-aliasing ON (`Text16` 19 phase ≈ 223 ms, giảm 41% từ 376 ms):** Xóa chữ cũ (`18W`) và vẽ chữ mới (`14B`) chạy **đồng thời ngay từ `t = 0 ms`** (xóa sổ hoàn toàn khoảng trắng ~153 ms gây nháy ở `GL32`), mọi mức xám khử răng cưa đi thẳng 1 chiều (bỏ chớp đen `10..14→15` và bỏ đảo cực viền chữ), giữ nền giấy `15→15 = 0` tuyệt đối. Trang có ảnh minh họa vẫn tự động dùng `GL32` đầy đủ.
  - **Fast + Anti-aliasing ON (`Text4` 15 phase ≈ 176 ms, giảm từ 259 ms):** Nâng cấp sang bảng 4 mức xám `{0, 5, 10, 15}` đẩy thẳng 1 chiều hoàn toàn từ `t = 0 ms`, cực nhanh và không nháy.
- **Bắt cả sườn lên khi nhấc tay cảm ứng (`TOUCH_INT_PIN ANYEDGE`):** Giảm thêm 5–10 ms độ trễ phản hồi chạm màn hình.
