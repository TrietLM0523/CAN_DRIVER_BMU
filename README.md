# FPT BMS · gói project bốn cell

Để chạy hệ thống bốn biến trở, SHT35, OLED và CAN, hãy giữ nguyên bố cục thư mục `FPT_BMS` khi chép sang máy khác. Mỗi IDE chỉ cần import một project. Ứng dụng PC chạy bằng Python.

| Thành phần | Mở hoặc import | Kết quả sau khi build |
|---|---|---|
| BMU · S32K144EVB | **S32 Design Studio 3.4** → [S32_Projects/BMU_S32K144](S32_Projects/BMU_S32K144) | [Debug_FLASH/BMU_S32K144.elf](S32_Projects/BMU_S32K144/Debug_FLASH/BMU_S32K144.elf) |
| CMU · STM32F103 | **STM32CubeIDE** → [STM32_Projects/STM32_LED_CAN](STM32_Projects/STM32_LED_CAN) | [Debug/STM32_LED_CAN.elf](STM32_Projects/STM32_LED_CAN/Debug/STM32_LED_CAN.elf) |
| Công cụ PC | [BMS_PC](BMS_PC/README.md) | Báo cáo HTML và CSV |

## Import trong S32 Design Studio

1. Mở **S32DS 3.4** có hỗ trợ S32K1xx và GCC Arm 6.3. Chọn **File → Switch Workspace → Other…** và dùng một workspace trống nằm ngoài gói.
2. Vào **File → Import → General → Existing Projects into Workspace**. Ở **Select root directory**, chọn chính thư mục `FPT_BMS/S32_Projects/BMU_S32K144`. Chọn **BMU_S32K144**, **bỏ chọn Copy projects into workspace**, rồi **Finish**. Eclipse sẽ chỉnh sửa trực tiếp bản trong gói.
3. Chuột phải **BMU_S32K144 → Build Configurations → Set Active → Debug_FLASH**. Chọn **Project → Clean…** rồi **Build Project**. Trong Project Explorer, **Application/temperature.c** là file chứa `main()`; **BMU_Driver** liên kết tới `BMU_CAN_44/src`. Bảng mailbox nằm trong `BMU_Driver/Can_Cfg.c`.
4. Khi có board, chọn **Run → Debug Configurations… → GDB PEMicro Interface Debugging → BMU_S32K144_Debug_FLASH_PNE**. Kiểm tra **C/C++ Application** là `Debug_FLASH/BMU_S32K144.elf`, chọn probe **OpenSDA** và chip **S32K144F512M15**, nhấn **Debug**, rồi **F8 / Resume**. [Cấu hình debug](S32_Projects/BMU_S32K144/BMU_S32K144_Debug_FLASH_PNE.launch)

## Import trong STM32CubeIDE

1. Mở CubeIDE và chọn một workspace trống riêng. Vào **File → Import → General → Existing Projects into Workspace**, chọn `FPT_BMS/STM32_Projects/STM32_LED_CAN`, bỏ chọn **Copy projects into workspace** rồi **Finish**. Nếu IDE báo tên project đã tồn tại, chuyển sang workspace trống để mở đúng bản trong gói.
2. Chọn cấu hình **Debug**, chạy **Project → Clean… → Build Project**. Điểm vào của CMU là [Core/Src/main.c](STM32_Projects/STM32_LED_CAN/Core/Src/main.c).
3. Khi có ST-LINK, chọn **Run → Debug Configurations… → STM32 C/C++ Application → STM32_LED_CAN Debug**. Xác nhận ELF là `Debug/STM32_LED_CAN.elf`, nhấn **Debug → Resume**. [Cấu hình debug](<STM32_Projects/STM32_LED_CAN/STM32_LED_CAN Debug.launch>)

## Chạy ứng dụng PC

Từ thư mục `FPT_BMS`, mở bảng điều khiển bằng Python 3.10 trở lên có Tkinter.

```powershell
python -m pip install -r BMS_PC/requirements.txt
python BMS_PC/bms_pc.py gui
```

Chọn **OpenSDA** cho BMU và **USB–UART** cho CMU, rồi nhấn **Kết nối**. Bàn thử ngày 11/12/2026 dùng **COM8** và **COM7**. Có thể chọn **Chỉ theo dõi BMU** khi thiếu adapter của STM32. Khi chưa có board, chạy `python BMS_PC/bms_pc.py replay` để đọc log mẫu. [Hướng dẫn app](BMS_PC/README.md) · [Phiên GUI trên hai board](acceptance/pc-gui-uart/report.html)

## Thành phần đi kèm

- [BMU_CAN_44](BMU_CAN_44) chứa driver FlexCAN0, CanIf và các test Unity. [CAN_LED_Demo](CAN_LED_Demo) chứa mã ứng dụng BMU, các script kiểm thử, DBC, sơ đồ dây và log bàn thử.
- [S32K144_Button_RGB](S32_Projects/S32K144_Button_RGB) cung cấp startup, device header và linker script cho BMU. Có thể import project này riêng khi làm bài driver TV1. Mã SHT35 và OLED đang chạy trên STM32 nằm trong [Core/Src/cmu_i2c.c](STM32_Projects/STM32_LED_CAN/Core/Src/cmu_i2c.c).
- [docs](docs) chứa đặc tả nhóm v2.4, tài liệu AUTOSAR, S32K1xx Reference Manual, AN5413 và ảnh pinout. Báo cáo nghiệm thu lịch sử dẫn chiếu phiên bản `FPT_BMS.pdf`; bản đặc tả có trong gói hiện tại là [Bao-cao-dac-ta-BMS-CAN-v2.4.docx](docs/Bao-cao-dac-ta-BMS-CAN-v2.4.docx).
- [firmware_verified](firmware_verified) chứa hai ELF đã được nạp và đọc lại trong lượt nghiệm thu ngày 10/12/2026. Khi sửa code, dùng ELF vừa build trong project IDE tương ứng. [Kết quả bàn thử lịch sử](CAN_LED_Demo/NGHIEM_THU_4_CELL.md)

## Kiểm tra gói

Đã clean build hai project từ workspace IDE mới trên Windows bằng S32DS 3.4 và STM32CubeIDE 2.2.0. Cả hai link thành công với **0 lỗi, 0 cảnh báo biên dịch**. Lặp lại import/build từ bản sao ở đường dẫn khác có khoảng trắng cũng thành công. Đã kiểm tra symbol `main` của BMU trỏ tới `temperature.c` và ELF có `Protection_Tick`, `Console_Init` cùng `CanIf_Transmit`. Log S32DS còn thông báo ở mức IDE về plugin GHS và bộ lập chỉ mục CDT. [Log S32](acceptance/BMU_S32K144-build.log) · [Symbol BMU](acceptance/BMU_S32K144-symbols.log) · [Log STM32](acceptance/cube-build.log)

Phần dữ liệu nạp Flash của bản STM32 build lại khớp bản đã nghiệm thu. Project S32 mới dùng cấu hình managed build của IDE và sinh ảnh Flash khác với bản `s32-temperature.elf` build bằng Python trước đây. Chạy trên hai board với ELF mới **CHƯA CHẠY**.

Các script dòng lệnh cho S32 dùng biến `S32DS_HOME` trỏ đến thư mục cài đặt **chứa `eclipse` và `S32DS`**. Trên máy hiện tại, script tự tìm bản cài `S32_VER3.4` cạnh thư mục tổng. Trong IDE, chọn project và build theo hướng dẫn ở trên.
