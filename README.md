# vux: Windows 11 mang giao diện macOS

![Hình nền](wallpaper/hinh-nen-github-3d.png)

- **Thanh trên và dock** kiểu macOS: menu tiếng Việt của ứng dụng đang mở, thẻ Wi‑Fi, âm thanh, pin, lịch, Trung tâm điều khiển, xem trước cửa sổ khi trỏ chuột, Launchpad.
- **Widget kính mờ** cùng màu với thanh trên, tự đổi theo chế độ sáng/tối của Windows: đồng hồ, thời tiết, lịch, âm lượng, độ sáng, nhạc đang phát, CPU, RAM, ổ đĩa.
- **Thêm tiện ích** bằng chuột phải trên widget: ảnh, ghi chú, việc cần làm, giờ thế giới, đếm ngược và nhiều loại khác.
- **Hình nền có sóng ánh sáng**, tự nghỉ khi bị ứng dụng che kín.

## Trong kho có gì

| Thư mục | Nội dung |
|---|---|
| `Muelle/` | Dock và thanh trên (Rust), sửa từ [Muelle](https://github.com/crafter-station/Muelle) 0.1.48, giấy phép MIT |
| `MacWidgets/` | Widget cho [Rainmeter](https://www.rainmeter.net), kính vẽ bằng Python (NumPy, Pillow) |
| `wallpaper/wave/` | `wave.exe` (C++20): sóng ánh sáng, thẻ của thanh trên, thanh trượt, thẻ nhạc, tiện ích |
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

Để dùng widget, chép `MacWidgets` vào `Documents\Rainmeter\Skins`, chép `wave.exe`, `wave.hlsl`, `back.png`, `front.png` vào `MacWidgets\@Resources\Wave`, và đổi `#@#Python\pythonw.exe` trong `Panel\Panel.ini` thành đường dẫn `pythonw.exe` của máy bạn.

`dong-goi/lam.sh` gói lại bộ đang cài trên máy thành một file `.exe`. Lệnh này cần bộ giao diện đã cài sẵn, bản dock từ `bash build/build-goi.sh build --release -p muelle -p muelle-hook`, và lấy biểu tượng từ một bản `muelle.exe` trong `backup/`; đường dẫn nằm đầu file `dong_goi.py`. Trong `Panel.ini` đã cài phải dùng đường dẫn `pythonw.exe` đầy đủ.

`wallpaper/github/build.py` và `wallpaper/depth/*.py` đọc dữ liệu tải từ GitHub API và phông chữ; những file đó không kèm trong kho.

## Giấy phép

`Muelle/` giữ giấy phép MIT của tác giả gốc (`Muelle/LICENSE`). Rainmeter (GPL 2), Python, NumPy và Pillow có giấy phép riêng và không nằm trong kho. Đây không phải sản phẩm của Apple.
