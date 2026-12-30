## Meta Page 2.3.0-beta.8

- **Tinh chỉnh `Text16 v3` (19 phase ≈ 223 ms) & `Text4 v3` (17 phase ≈ 200 ms) — vừa sạch bóng mờ như `beta.7`, vừa hiện mượt AA trong 1 nhịp duy nhất:**
  - **Giữ nguyên 100% độ sạch bóng mờ của `beta.7`:** Dùng bộ xóa chuẩn nhà máy E-Ink (`my_waveform_du.h`: `18W..7W`) + 1 xung bù nền giấy trắng toàn trang (`MODE_KEEP_WHITE`, `15→15`).
  - **Bỏ hẳn hiện tượng "đậm dày lên rồi rút mỏng AA" của `beta.7`:** Thay pha vẽ `15→g` từ `18B + 10W` sang tăng trực tiếp 1 chiều không lố đen (`18B` cho lõi chữ cân bằng DC `0` với `18W` xóa, `1..13B` mịn trực tiếp cho viền AA), đồng thời **tăng tốc lật trang nhanh hơn `beta.7` ~117 ms** (`223 ms` thay vì `340 ms`, giữ 0% nháy trắng).
  - **Fast + AA ON (`Text4 v3`, 17 phase ≈ 200 ms):** Áp dụng cùng kiến trúc xóa mạnh `16W..7W` + vẽ mượt trực tiếp `16B / 5B / 2B` + bù nền trắng toàn trang.
