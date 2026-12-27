# vux: Windows 11 mang giao diện macOS

![Hình nền](wallpaper/hinh-nen-github-3d.png)

- **Thanh trên và dock** kiểu macOS: menu tiếng Việt của ứng dụng đang mở, thẻ Wi‑Fi, âm thanh, pin, lịch, Trung tâm điều khiển, xem trước cửa sổ khi trỏ chuột.
- **Bảng Ứng dụng** mở bằng phím Win, thay cho Start của Windows: ứng dụng đã ghim, ứng dụng và tệp dùng gần đây, tất cả ứng dụng dạng lưới, danh sách hoặc danh mục, tìm kiếm, khóa máy, ngủ, tắt máy.
- **Mission Control** thay cho Task View (Win+Tab) và **hàng ứng dụng có hình cửa sổ** thay cho Alt+Tab.
- **Widget kính lỏng** cùng màu với thanh trên, tự đổi theo chế độ sáng/tối của Windows: đồng hồ, thời tiết, lịch, âm lượng, độ sáng, nhạc đang phát, CPU, RAM, ổ đĩa, và GPU, NPU, Wi‑Fi nếu máy có.
- **Thêm tiện ích** bằng chuột phải trên widget: ảnh, ghi chú, việc cần làm, giờ thế giới, đếm ngược và nhiều loại khác.
- **TOEIC mỗi ngày**: widget ôn TOEIC Nói và Viết với từ mới, bài nói có thu âm, bài viết, 30 bài hằng ngày và 4 đề thi thử theo cấu trúc và thời gian của đề thật. Đề tự soạn, máy không tự chấm điểm.
- **Bật/tắt dock**: tắt dock để dùng lại thanh taskbar của Windows, các phần khác vẫn chạy.
- **Hình nền có sóng ánh sáng**, đổi màu như đèn bàn phím: chọn hoặc phối tối đa 8 màu, đứng yên, chảy, đổi dần hoặc thở. Tự nghỉ khi bị ứng dụng che kín.
- **Nhiều màn hình**: dock, hình nền sóng và widget có trên mọi màn hình; các bảng mở ở màn hình có con trỏ chuột.

## Trong kho có gì

| Thư mục | Nội dung |
|---|---|
| `Muelle/` | Dock và thanh trên (Rust), sửa từ [Muelle](https://github.com/crafter-station/Muelle) 0.1.48, giấy phép MIT |
| `MacWidgets/` | Widget cho [Rainmeter](https://www.rainmeter.net), kính vẽ bằng Python (NumPy, Pillow) |
| `wallpaper/wave/` | `wave.exe` (C++20): sóng ánh sáng, thẻ của thanh trên, bảng Ứng dụng, Mission Control, Alt+Tab, thanh trượt, thẻ nhạc, tiện ích |
| `wallpaper/` | Hình nền và mã tạo ra chúng |
| `dong-goi/` | Bộ cài một file: chạy là xong, có gỡ cài đặt |
| `build/` | Lệnh dựng dock |

## Dựng từ mã nguồn

Các lệnh dùng đường dẫn cố định, nên hãy đặt kho ở `E:\MacUI`:

```
git clone https://github.com/lamvu-ha/vux E:\MacUI
```

Cần có: Windows 11, Git Bash, Rust (`stable-x86_64-pc-windows-gnu`), [Windhawk](https://windhawk.net) (dùng trình biên dịch Clang đi kèm), Rainmeter 5, Python 3.12 với `numpy` và `pillow`, và Muelle 0.1.48 bản chính thức.

```bash
bash build/build-dock.sh             # dock: build/target/release/muelle.exe
bash wallpaper/wave/build.sh         # wallpaper/wave/wave.exe
```

Để dùng widget, chép `MacWidgets` vào `Documents\Rainmeter\Skins`, chép `wave.exe`, `wave.hlsl`, `back.png`, `front.png`, `bai-hoc.txt`, `de-thi.txt` và thư mục `Tranh` vào `MacWidgets\@Resources\Wave`, và đổi `#@#Python\pythonw.exe` trong `Panel\Panel.ini` thành đường dẫn `pythonw.exe` của máy bạn.

`dong-goi/lam.sh` gói lại bộ đang cài trên máy thành một file `.exe`. Lệnh này cần bộ giao diện đã cài sẵn, bản dock từ `bash build/build-goi.sh build --release -p muelle -p muelle-hook`, và lấy biểu tượng từ một bản `muelle.exe` trong `backup/`; đường dẫn nằm đầu file `dong_goi.py`. Trong `Panel.ini` đã cài phải dùng đường dẫn `pythonw.exe` đầy đủ.

`wallpaper/github/build.py` và `wallpaper/depth/*.py` đọc dữ liệu tải từ GitHub API và phông chữ; những file đó không kèm trong kho.

## Giấy phép

`Muelle/` giữ giấy phép MIT của tác giả gốc (`Muelle/LICENSE`). Rainmeter (GPL 2), Python, NumPy và Pillow có giấy phép riêng và không nằm trong kho. Ảnh trong `wallpaper/wave/Tranh/` thuộc phạm vi công cộng hoặc CC0, nguồn từng tấm ở `nguon.txt`. Đây không phải sản phẩm của Apple. TOEIC là nhãn hiệu của ETS; dự án này không liên quan đến ETS.
