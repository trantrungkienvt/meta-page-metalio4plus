# Meta Page

<p align="left">
  <a href="README.md">English</a> · <strong>Tiếng Việt</strong>
</p>

**Đọc sách của riêng bạn, mở máy lên là đọc tiếp đúng trang đang dở.**

Firmware đọc sách mã nguồn mở dành riêng cho **Metalio E-Ink 4 Plus** (`ESP32-S31NRV16`, màn hình E-Ink 4.7" 684×1216, 16 MB Flash, 16 MB PSRAM, đèn nền 2 màu trắng/vàng). Chép trực tiếp tệp EPUB hoặc TXT vào thẻ nhớ để đọc ngoại tuyến không phân tâm, hoặc đồng bộ chính xác vị trí đọc với KOReader.

[Web Flasher](https://trantrungkienvt.github.io/meta-page-metalio4plus/) · [Bản phát hành (EN / VI)](https://github.com/trantrungkienvt/meta-page-metalio4plus/releases) · [OTA Manifest](https://raw.githubusercontent.com/trantrungkienvt/meta-page-metalio4plus/gh-pages/manifest.json)

<p align="center">
  <a href="docs/screenshots/readme-gallery-1.png">
    <img src="docs/screenshots/readme-gallery-1.png" width="880" alt="Meta Page 2.0.0: Thư viện, Trang đọc, Công cụ đọc và Xem trước bố cục trực tiếp">
  </a>
</p>
<p align="center">Thư viện · Trang đọc · Công cụ đọc (Đèn nền &amp; Chế độ tối) · Xem trước bố cục trực tiếp</p>

<p align="center">
  <a href="docs/screenshots/readme-gallery-2.png">
    <img src="docs/screenshots/readme-gallery-2.png" width="880" alt="Meta Page 2.0.0: Nhảy nhanh, Thống kê đọc sách, Nguồn & Ngủ và Màn hình khóa Ghép bìa tủ sách">
  </a>
</p>
<p align="center">Nhảy nhanh · Thống kê đọc sách · Nguồn &amp; Ngủ · Màn hình khóa Ghép bìa tủ sách</p>

<p align="center">
  <a href="docs/screenshots/readme-gallery-3.png">
    <img src="docs/screenshots/readme-gallery-3.png" width="880" alt="Meta Page 2.0.0: Đồng bộ KOReader, Chế độ làm mới & Panel VCOM, Đầu & Chân trang, và Trình quản lý tệp">
  </a>
</p>
<p align="center">Đồng bộ KOReader · Làm mới &amp; Panel VCOM · Đầu &amp; Chân trang · Trình quản lý tệp</p>

> [!NOTE]
> **Meta Page** được thiết kế tối ưu riêng cho **Metalio E-Ink 4 Plus**. Trang [Web Flasher](https://trantrungkienvt.github.io/meta-page-metalio4plus/) hỗ trợ nạp bản `2.0.0` mới nhất hoặc quay lại bất kỳ bản cũ nào (`1.0.0+`). Máy đã cài Meta Page có thể cập nhật trực tiếp qua Wi-Fi tại **Settings → Firmware Update**.

## Có gì mới ở bản 2.0.0

- Thiết kế lại toàn bộ giao diện theo phong cách **Literata Duo** gọn gàng, tương phản cao trên mọi tab, menu đọc sách và màn hình con.
- Gộp thanh chuyển mục trong trình đọc thành 1 hàng (`Contents · Layout · Sync · Mode`), mở rộng khung Live Preview và hỗ trợ lật trang xoay vòng.
- Thêm màn hình khóa **Bookshelf Collage** ghép bìa sách thật nghiêng 15° kèm công tắc **Recent / Random**, tùy chỉnh tiêu đề và xem trước trực tiếp.
- Nâng cấp **File Explorer** với đầy đủ **Copy / Paste**, **Move**, **Rename**, **New Folder** và **Delete**.
- Thêm tính năng **bật/tắt đèn nền** cho phím AI, tăng lực rung phản hồi +50%, menu chọn dạng droplist cho Header & Footer và lưu tiến độ theo tên file sách dễ nhận biết trong `MetaPage/books/`.
- Sửa lỗi trượt thanh Panel VCOM bước 50 mV, canh giữa con trỏ Quick Jump, cập nhật sơ đồ phần cứng Metalio E-Ink 4 Plus trong Help và sửa cắt chữ ở Lịch năm, Thống kê sách & Giới thiệu.

## Tính năng nổi bật

- **Giao diện Literata Duo & Đọc ngoại tuyến**: Tích hợp sẵn bộ chữ **Literata Regular & Bold (OFL 1.1)** hiển thị tiếng Việt sắc nét, đọc trực tiếp EPUB/TXT, **Popup chú thích nổi**, **Dark Mode**, **Quick Jump** (nhảy theo chương hoặc phần trăm) và xem trước trực tiếp 2 chế độ **Publisher / Uniform** (font, 5 mức độ đậm, cỡ chữ, giãn dòng, lề, khoảng cách đoạn, thụt đầu dòng, canh lề).
- **Màn hình khóa Ghép bìa & Pin bền bỉ**: 5 chế độ màn hình chờ (**Bìa sách**, **Giữ nguyên trang đang đọc**, **Tối giản**, **Ảnh tùy chọn / PNG trong suốt phủ lên trang đọc**, và **Bookshelf Collage** ghép bìa sách có chọn Recent/Random & tiêu đề tùy chỉnh); ngủ 2 tầng **Auto Sleep** (`0–60 phút`) và **Auto Power Off** (`0–360 phút`) chỉ hao ~0–1% pin qua đêm.
- **Màn hình E-Ink & Đèn nền 2 màu**: 3 chế độ làm mới **Clear**, **Balanced** (16 mức xám), **Fast**, tùy chỉnh chu kỳ full refresh, hiệu ứng lật trang thử nghiệm, thanh trượt chỉnh **Panel VCOM** trực tiếp (`-1000` đến `-3000 mV`, bước `50 mV`), ngắt cao áp tức thì chống bóng mờ ngoài nắng và thanh kéo **Độ sáng / Độ ấm** kèm nút tinh chỉnh `±1%`.
- **Đầu/Chân trang & Thống kê đọc sách**: Tùy biến đầy đủ thanh tiêu đề, đồng hồ, tiến độ, pin, thanh tiến trình qua menu droplist; tích hợp **Thống kê đọc sách** với biểu đồ 7 ngày, lịch nhiệt theo năm/tháng và thống kê chi tiết từng cuốn.
- **Tùy biến phím cứng, cảm ứng & Rung**: Gán lại chức năng cả 6 phím (`AI` hỗ trợ bật/tắt đèn nền toàn cục, `Vol+`, `Vol−`, `Nút cam`, `2 phím cảm ứng dưới`), lưới chạm `3×3` khi đọc và bật/tắt rung phản hồi.
- **Quản lý tệp, Tải font & Kết nối**: **File Explorer** đầy đủ (**Copy / Paste**, **Move**, **Rename**, **New Folder**, **Delete**), tải font CJK qua Wi-Fi (**Download Fonts**, bật cùng lúc tới 6 font fallback), truyền sách qua **USB & Wi-Fi**, **KOReader Sync**, từ điển ngoại tuyến **StarDict**, lưu tiến độ dễ đọc tại `MetaPage/books/` và cập nhật **OTA qua Wi-Fi**.

## Bắt đầu nhanh

1. Kết nối **Metalio E-Ink 4 Plus** với máy tính bằng cáp USB dữ liệu và mở [Web Flasher](https://trantrungkienvt.github.io/meta-page-metalio4plus/) bằng Chrome hoặc Edge.
2. Nếu cài lần đầu từ firmware gốc, chọn **Full Clean Install (Erase Flash)**; máy đã cài Meta Page `1.0.0+` có thể cập nhật thẳng qua Wi-Fi tại **Settings → Firmware Update**.
3. Chép sách EPUB/TXT vào thư mục `Books/` trên thẻ nhớ (qua đầu đọc thẻ, USB Transfer hoặc Wi-Fi Transfer).

```text
Thẻ nhớ TF/
├── Books/          Tệp EPUB và TXT (hỗ trợ thư mục con)
├── Fonts/          Font TTF / OTF bổ sung & font CJK tải về
├── LockScreens/    Ảnh nền màn hình chờ PNG / JPEG tùy chọn
├── Dictionaries/   Từ điển StarDict tùy chọn
└── MetaPage/       Cài đặt, tiến độ đọc (MetaPage/books/<Tên sách>/), bộ nhớ đệm & nhật ký
```

> [!IMPORTANT]
> Thiết bị không hỗ trợ tháo/lắp nóng thẻ nhớ — hãy tắt nguồn hoặc khởi động lại máy sau khi tháo/lắp thẻ TF.

## Tự biên dịch trên máy tính (Windows / ESP-IDF v6.1)

```powershell
$env:PICO_PAGE_CLEAN_VERSION = "1"
. "C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1"
idf.py -C firmware -B build\metalio4plus `
  -D PICO_PAGE_BOARD=metalio_e_ink4_plus `
  -D SDKCONFIG_DEFAULTS=board_metalio_e_ink4_plus/sdkconfig.defaults `
  build
```

Chạy máy ảo trên Windows (MSYS2 UCRT64):

```powershell
.\run_simulator.bat
```

## Ghi nhận & Giấy phép

**Meta Page** là bản phát triển độc lập từ [Pico Page](https://picopage.wulu.zone/) (giấy phép [GPL-3.0-or-later](LICENSE) kèm ngoại lệ liên kết ESP-IDF), xây dựng trên [ESP-IDF](https://github.com/espressif/esp-idf), epdiy và tham khảo KOReader/CREngine. Bộ chữ mặc định **Literata** tuân theo giấy phép [SIL OFL 1.1](https://scripts.sil.org/OFL).
