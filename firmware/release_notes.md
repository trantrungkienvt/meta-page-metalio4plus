## Meta Page 2.1.1-beta.4

- **SC7A20H Hardware Stream FIFO (32 mẫu @ 200Hz):** Khắc phục triệt để lỗi rớt ~50% xung trên bus I²C 100 kHz của Metalio 4 Plus; giãn chu kỳ đọc touch/IO lúc rảnh (vẫn nhận ngắt tức thì) để giải phóng bus I²C.
- **Sửa trục Wrist Flick chuẩn Metalio 4 Plus:** Xoay đúng trục `-Y` (ngang trái/phải) & `X` (cúi/ngửa) theo bố trí PCB gốc của hãng CloudZao, hiệu chỉnh ngưỡng `220 / 320 / 440 mg`.
- **Hiệu chỉnh Double-Tap Back cho thân máy & ốp Metalio:** Giảm ngưỡng xuống `110 / 190 / 300 mg`, nới biên ngang nhẹ, giữ nguyên Quiet Valley và khóa chống đặt bàn 200ms.
