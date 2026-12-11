# Công cụ PC cho BMS hai ECU

Chạy các lệnh dưới đây trong PowerShell tại thư mục `BMS_PC`, với Python 3.10 trở lên. Công cụ đọc lại log khi chưa có board, theo dõi hai cổng UART khi có board và xuất báo cáo HTML/CSV cho từng phiên. Firmware tương thích là target `s32-temperature` của `CAN_LED_Demo/build.py` và project CubeIDE `STM32_Projects/STM32_LED_CAN`. Yêu cầu FR11–FR13, TR6 và TR20 (FPT_BMS.pdf, tài liệu nghiệm thu cũ)

## Bảng điều khiển khi có board

Chạy hai lệnh sau từ `BMS_PC`, hoặc mở `bms_pc.py` trong IDE và chọn **Run** sau khi đã cài thư viện.

```powershell
python -m pip install -r requirements.txt
python bms_pc.py gui
```

1. Chọn cổng **OpenSDA** của S32K144 và cổng **USB–UART** của STM32. Bấm **Quét cổng** nếu vừa cắm adapter, rồi **Kết nối**. Chọn **Chỉ theo dõi BMU** để đọc dữ liệu và điều khiển S32 khi thiếu cổng STM32.
2. Xem C1–C4 theo V, trạng thái BMU, cờ lỗi, contactor mô phỏng và TEC/REC. Các giá trị được cập nhật theo mẫu BMU. Khi mất mẫu trong 2 giây, dòng trạng thái báo mất dữ liệu và màn hình giữ mẫu cuối cùng.
3. Bấm **STATUS** để lấy trạng thái. Chọn **adc → Gửi** để đọc biến trở thật hoặc **balanced → Gửi** để mô phỏng bốn cell 3,400 V. Nhật ký hiện phản hồi `OK` của STM32. **RESET** và **START** là lệnh do người vận hành gửi cho BMU.
4. Chọn **Ngắt kết nối → Mở báo cáo phiên**. Mỗi phiên có `events.csv` và `report.html` trong `runs`. Khi kết thúc một chế độ mô phỏng do GUI đặt, app yêu cầu STM32 trở lại `adc` và ghi phản hồi.

Ngày 11/12/2026, GUI đã đọc BMU thật trên **COM8** và gửi ba lệnh tới CMU qua **CP2102 COM7**, cả ba nhận `OK`. BMU báo bốn cell cùng 3,400 V khi chọn `balanced`; khi về `adc`, mẫu tiếp theo là 2,500 / 3,064 / 3,345 / 4,295 V. Trạng thái FAULT vẫn chốt với OV và UV, contactor mở. [CSV bàn thử](../acceptance/pc-gui-uart/events.csv) · [Báo cáo HTML](../acceptance/pc-gui-uart/report.html)

## Dùng ngay khi chưa có board

Từ bất kỳ bản sao nào của thư mục này, chạy thử 7 mẫu đi kèm bằng `python bms_pc.py replay`. Ví dụ, tại tick 17.830 ms, C2 đạt 4.300 mV, BMU chuyển FAULT với cờ OV và mở contactor. [Dữ liệu mẫu](example.log)

Để đọc toàn bộ bản ghi trong repo, chạy lệnh sau.

```powershell
python bms_pc.py replay ..\CAN_LED_Demo\build\s32-temperature\four-cell-hil.log
```

Mở `report.html` trong thư mục phiên mà chương trình in ra. Báo cáo có bảng kết quả theo phép kiểm tra và nhật ký theo thứ tự thời gian. Mở `events.csv` trong Excel để lọc theo kịch bản, cờ lỗi hoặc trạng thái. Mỗi lần chạy tạo một thư mục mới trong `runs`. Dùng `--out <thư-mục>` để chọn nơi lưu.

Đầu vào có thể là log bàn thử của nhóm, file UART gồm một JSON BMU mỗi dòng hoặc `events.csv` từ một phiên trước. Khi đọc log lưu, PASS/FAIL là kết quả ghi trong log gốc. Một bước chuẩn bị như xác nhận đóng contactor cũng có thể có một dòng PASS. Log UART thô chỉ chứa số đo. Với log lịch sử thiếu giờ PC, cột `pc_utc` để trống và `bmu_ms` giữ giá trị tick của BMU. Chế độ `replay` chỉ dùng thư viện chuẩn của Python.

## Khi có hai board

1. Nối USB OpenSDA của **S32K144** với PC. Nối USB-TTL mức logic 3,3 V với **STM32** qua PA9/TX → RX adapter, PA10/RX ← TX adapter, GND chung. Đóng terminal khác đang giữ hai cổng.
2. Cài thư viện serial và xem tên cổng trên máy.

   ```powershell
   python -m pip install -r requirements.txt
   python -m serial.tools.list_ports -v
   ```

3. Mở chế độ theo dõi. Thay `COM8` và `COM9` bằng cổng OpenSDA và USB-TTL vừa nhận diện. Cả hai dùng **115200, 8N1**.

   ```powershell
   python bms_pc.py live --bmu COM8 --cmu COM9
   ```

   Thử `bmu STATUS` để xem trạng thái. Dùng `cmu balanced` để đặt bốn cell ở 3.400 mV. Sau khi hết lỗi và dữ liệu ổn định, `bmu RESET` xóa chốt lỗi theo điều kiện firmware; `bmu START` bắt đầu tiền nạp. Lệnh `cmu adc` trở về đọc bốn biến trở. Gõ `help` để xem danh sách và `quit` để đóng phiên. STM32 xác nhận bằng `OK` hoặc `ERR`. Với S32, xem kết quả lệnh qua mẫu trạng thái JSON tiếp theo.

4. Để chạy thử tự động, thoát `live` và chọn một trong hai lệnh sau.

   ```powershell
   python bms_pc.py suite --bmu COM8 --cmu COM9 --cases hot humid missing
   python bms_pc.py suite --bmu COM8 --cmu COM9 --repeat 10
   ```

Mỗi ca đặt CMU về `balanced`, thu log trong 4 s, gửi RESET và chờ điều kiện an toàn. PC chỉ gửi kích thích sau khi BMU xác nhận bốn cell 3.400 mV và contactor mô phỏng đã đóng. Nếu cần, PC gửi START để vào trạng thái chạy. Khi kết thúc phiên có đổi chế độ, PC yêu cầu CMU trở về `adc` và ghi nhận phản hồi. Nếu đường truyền mất giữa hai lệnh, báo cáo ghi rõ tình trạng chưa xác minh. Lỗi chốt trên BMU vẫn cần phục hồi theo điều kiện của firmware.

| Ca tự động | Điều kiện PC kiểm tra qua JSON của BMU |
|---|---|
| `charge`, `discharge` | C2 vượt 4.250 mV hoặc thấp hơn 2.800 mV, đúng cờ OV hoặc UV, FAULT và mở contactor |
| `hot`, `humid` | Quá nhiệt gây FAULT, mở contactor và làm mát 100%. Độ ẩm cao gây WARNING, cờ DEW, làm mát ≥ 50% và contactor vẫn đóng |
| `missing`, `short` | Thiếu mẫu cell hợp lệ gây FAULT với cờ CAN_LOST và mở contactor |
| `crc`, `replay` | CRC sai hoặc bộ đếm lặp gây FAULT với cờ E2E và mở contactor |
| `invalid`, `sensor`, `alarm` | Dữ liệu cell vô lý, báo lỗi cảm biến mô phỏng hoặc cảnh báo khẩn gây FAULT với cờ SENSOR và mở contactor; ca `invalid` kiểm tra thêm C2 = 1.000 mV |
| `listen` | BMU ghi nhận CAN error passive, TEC ≥ 128, FAULT với cờ CAN_LOST và mở contactor |

### Đọc kết quả

`events.csv` lưu giờ UTC của PC, tick BMU, kịch bản, lệnh gửi, phản hồi, JSON gốc, C1–C4, trạng thái, cờ lỗi, contactor, yêu cầu làm mát, mặt nạ cân bằng, TEC/REC và trạng thái CAN. Lọc `event=TX` để xem lệnh, `SAMPLE` để xem số đo, `FAIL` hoặc `ERROR` để tìm ca trượt hoặc lỗi thu thập. `WARN` của PC khi mất JSON mô tả đường UART; cờ `CAN_LOST` trong mẫu là kết luận của BMU về đường CAN. Mã thoát 0 cho phiên thành công, khác 0 khi có lỗi hoặc ca trượt.

Các phép tự động trên kiểm tra phản ứng chức năng. JSON định kỳ 500 ms chỉ cho biết lúc PC quan sát được trạng thái. Các chỉ tiêu như phản ứng với `0x050` trong 20 ms cần bằng chứng thời gian từ MCU hoặc thiết bị đo. Kịch bản rút SHT35 và bus-off vật lý vẫn cần thực hiện tại bàn.

### Kiểm tra phần mềm PC

```powershell
python -m unittest -v
```

Các test chạy bằng dữ liệu trong bộ nhớ và thư mục tạm. Khi có `pyserial`, bộ test còn chạy lệnh `suite` qua hai đầu nối tiếp giả lập trên localhost để kiểm tra gửi lệnh, nhận phản hồi và thu báo cáo qua cùng đường mã dùng cho board.
