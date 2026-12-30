## Meta Page 2.3.0-beta.7

- **Khắc phục triệt để bóng mờ ở chế độ Balanced + AA ON (`Text16 v2`) và Fast + AA ON (`Text4 v2`) mà vẫn giữ 0% nháy trắng:**
  - **Balanced + AA ON (`Text16 v2`, 29 phase ≈ 340 ms):** Ghép trực tiếp **100% xung xóa gốc nhà máy E-Ink (`my_waveform_du.h`: `18W..7W`, mạnh gấp 2–2.6× trên viền khử răng cưa AA, 0% viền đen nháy)** với **100% đường cong xám gốc E-Ink (`my_waveform_gl.h`: `15→g`)** căn thẳng về **frame 0** (`18W` xóa và `18B` vẽ chạy đồng thời → **0% nháy trắng**, cân bằng DC `0 ± 1` tuyệt đối trên cả 16 mức xám).
  - **Fast + AA ON (`Text4 v2`, 21 phase ≈ 245 ms):** Nâng lực xóa lõi chữ `16W` và viền AA `14W / 12W` (mạnh gấp 2–2.4× bản cũ), giữ cân bằng DC `0` tuyệt đối trên cả 4 mức xám và 0% nháy trắng.
  - **Kích hoạt bù nền giấy trắng toàn trang (`MODE_KEEP_WHITE`):** Sửa lỗi `epd_hl_update_area` tự động bỏ qua xung duy trì `15→15`, giúp 1 xung trắng nhẹ giữ cả trang giấy (kể cả 4 lề) trắng đều không xỉn sau hàng chục trang lật trên `Text16`, `Text4` và `Balanced + AA OFF`.
