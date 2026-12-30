## Meta Page 2.3.0-beta.6

- **Sửa lỗi Read VCOM (TPS65185) bị tăng dần sau mỗi lần bấm:**
  - Chuyển sang thuật toán **tìm điểm cân bằng không trôi 2 điểm cố định (Two-Point Zero-Drift Equilibrium)** tại hai mốc nạp sẵn cố định `-800 mV` và `-2800 mV` (cùng cửa sổ quét 20 khung `NULL` + trung bình phần cứng `AVG=4×`) kèm 1 lượt đo kiểm chứng tại đúng điểm nghiệm `V_eq`.
  - Loại bỏ hoàn toàn hiện tượng cộng dồn điện tích trên tụ lọc `C_VCOM` theo mức VCOM cũ (`1240 → 1280 → 1320 → 1360 mV`): kết quả giờ độc lập hoàn toàn với VCOM hiện tại và lặp lại ổn định ở đúng 1 mức cân bằng thật của tấm màn (~1.3 giây/lần đo).
- **Giữ nguyên toàn bộ cải tiến từ `beta.5`:**
  - Đọc VCOM tức thì từ RTC RAM / NVS (`0 ms` chặn boot/wake Deep Sleep), bắt tay BT chuẩn CloudZao/TreaderOS + hiển thị rõ chẩn đoán BT & TPS65185.
  - Tăng tốc mở máy từ Deep Sleep v2 (RTC RAM Book Identity Cache bỏ qua bước hash SHA-256 + ghi log timing từng bước vào `sleep_diag.log`).
