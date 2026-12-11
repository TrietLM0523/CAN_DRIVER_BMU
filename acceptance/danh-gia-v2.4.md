# Đánh giá FPT BMS theo đặc tả v2.4

**11/12/2026.** Hệ thống đã chạy trọn luồng demo từ biến trở trên STM32 qua CAN đến quyết định bảo vệ trên S32K144 và màn hình PC. Còn sai khác trong giao thức, logic bảo vệ và lịch xử lý, cùng những chỉ tiêu thời gian chưa đo. Phép đánh giá dùng 33 yêu cầu ở phần B, cách đo ở C.13 và nội dung ca thử ở C.10 của [đặc tả v2.4 ngày 09/12/2026](../docs/Bao-cao-dac-ta-BMS-CAN-v2.4.docx).

## Kết quả trên hệ thống hiện có

- GUI đã nhận BMU qua OpenSDA, gửi lệnh cho CMU qua CP2102 và nhận `OK`. Khi chọn `balanced`, BMU thấy bốn cell cùng 3,400 V. Khi quay về ADC, BMU thấy 2,500 / 3,064 / 3,345 / 4,295 V, chốt OV và UV, giữ contactor mô phỏng hở. [CSV hai board](pc-gui-uart/events.csv)
- Driver có log Unity **26/26 trên host ở từng cấu hình trong bốn cấu hình**, và **17/17 trên S32K144 loopback**. Đã có log clean build của hai project IDE. Bằng chứng nạp và chạy bản BMU trên bàn gắn với ELF `s32-temperature.elf`; bản managed build của IDE sinh ảnh khác. [Host](../BMU_CAN_44/build/host.log) · [Loopback](../BMU_CAN_44/build/loopback-board.log) · [Nghiệm thu firmware](../CAN_LED_Demo/NGHIEM_THU_4_CELL.md) · [Build trong IDE](../README.md)
- Log bàn có mười lượt cho tám dạng kích thích tương ứng F1, F4–F10. F7 dùng 1,000 V trong khi v2.4 yêu cầu 5,095 V. F9 dùng chế độ mô phỏng lỗi cảm biến. F1 ghi nhận error passive, TEC = 128 kèm mất bản tin. F2 bus-off và F3 tranh chấp ưu tiên kéo dài còn thiếu log vật lý. [Log bàn](../CAN_LED_Demo/build/s32-temperature/four-cell-hil.log) · [Các điều kiện kiểm tra log](../CAN_LED_Demo/tests/test_hil_record.py)
- Lượt đánh giá chạy lại `python -m unittest discover -s FPT_BMS/BMS_PC -q` được **20/20**. Hai bộ pytest `test_wire_format.py` và `test_hil_record.py` được **23/23**, gồm 12 kiểm tra DBC và 11 kiểm tra bản ghi cũ. Các lần chạy này dùng host. [Test DBC](../CAN_LED_Demo/tests/test_wire_format.py) · [Test GUI](../BMS_PC/test_bms_gui.py)

## Đối chiếu 33 yêu cầu

**Khớp cấu hình** có nghĩa là có thể đối chiếu được với mã và cấu hình bàn hiện tại. **Một phần** ghi nhận chức năng đã có cùng điều kiện còn thiếu. **Lệch** có ít nhất một hành vi hoặc tham số cụ thể khác v2.4. **Thiếu số liệu** cần phép đo hoặc hồ sơ để ra quyết định. Đếm mỗi Req một lần cho kết quả **2 khớp cấu hình, 14 một phần, 12 lệch, 5 thiếu số liệu**. Các Req có mức quan trọng khác nhau nên số đếm này không quy đổi thành phần trăm tiến độ.

| Req | Mức | Kết quả và điều kiện còn thiếu |
|---|---|---|
| 1 | Một phần | Bốn kênh PA0–PA3 dùng ADC, DMA, trung bình 8 mẫu, phát `0x110` đặt lịch 100 ms. Chưa có chuỗi timestamp trên bus chứng minh ±5 ms. |
| 2 | Thiếu số liệu | Chưa có bảng đồng hồ đối chứng với số đọc từng kênh trên dải 2,5–4,3 V để kết luận sai số ≤20 mV. |
| 3 | Một phần | Có SHT35 và frame `0x120` đặt lịch 500 ms. Thiếu số đo chu kỳ ±10 ms và đối chứng nhiệt độ, độ ẩm. |
| 4 | Một phần | Có kiểm tra CRC/I²C và bộ đếm lỗi cảm biến. F9 đã thử bằng firmware CMU. Cần thử ngắt cảm biến thật và đo ≤1,5 s. |
| 5 | Khớp cấu hình | Classic CAN 11 bit, 500 kbit/s, điểm lấy mẫu 87,5% theo bit timing của hai ECU, có dữ liệu qua bus thật. Biên dao động trong tài liệu là giá trị tính toán. Chân đưa tín hiệu ra board được ghi riêng dưới bảng. |
| 6 | Một phần | `0x200` đặt lịch 100 ms. Tải khoảng 0,65% là phép tính. Thiếu bản thu chu kỳ ±5 ms và tải bus thực. |
| 7 | Lệch | Có phát hiện CRC/bộ đếm và chốt lỗi. Bố cục và phép CRC khác C.6.3, thử chính vectơ v2.4 bị loại. Chưa đo hạn 15 ms sau khung sai thứ ba. |
| 8 | Lệch | Có echo `0x7E0 → 0x7E8` và bộ đếm RTT. Mốc đầu hiện lấy lúc xếp yêu cầu phát, mốc cuối khi ứng dụng đọc FIFO. Chưa có bản đo từ **phát xong** đến **nhận xong** với giới hạn <12 ms. |
| 9 | Lệch | Ngắt do hai mẫu quá/thấp áp liên tiếp hoạt động. Khung bị loại lại xóa bằng chứng mẫu trước, trái điều kiện Req 9. Chưa đo tiếp điểm mở ≤300 ms. |
| 10 | Một phần | Ngừng `0x110` dẫn tới FAULT và mở contactor mô phỏng. Thiếu mốc khung hợp lệ cuối đến khi tiếp điểm thực mở ≤350 ms. |
| 11 | Một phần | Đã thấy RESET lúc lỗi bị từ chối và RESET sau khi ổn định đưa về STANDBY. Chưa có phép đo sát biên 2 s ±50 ms với nút SW3 thật và đủ lượt theo C.13. |
| 12 | Thiếu số liệu | Chưa thấy log danh định liên tục 30 phút chứng minh 0 lần FAULT nhầm. |
| 13 | Lệch | Có tính % làm mát và điểm sương, nhưng nhánh 35 °C chưa có vòng trễ 1 °C. Nhóm dùng RGB thay quạt. Duty PWM tại quạt với dung sai ±5% chưa được nghiệm thu. |
| 14 | Lệch | Có mặt nạ cân bằng theo >100 / <50 mV và cờ báo lệch áp. Mặt nạ từng cell đi qua `0x210`, còn C.6.2 đặt bốn bit đó trong `0x200`. |
| 15 | Một phần | `closed` phản ánh tiếp điểm mô phỏng và về 0 trong FAULT. Thiếu phép kiểm tiếp điểm vật lý ở reset, mất nguồn và các trạng thái yêu cầu. |
| 16 | Lệch | Firmware BMU chính gọi `Can_MainFunction_BusOff` mỗi **10 ms**. Req 16 yêu cầu **5 ms**, hạn phát hiện ≤10 ms. Chưa đo bus-off vật lý. |
| 17 | Một phần | Có tầng ứng dụng thử lại theo các khoảng 100 ms rồi 1 s. Thiếu chuỗi sự kiện bus-off, thử lại, phục hồi và chứng minh contactor giữ hở trên bus thật. |
| 18 | Lệch | Firmware đọc error passive để báo trạng thái CAN. Máy trạng thái chưa dùng riêng điều kiện này để đổi ACTIVE → WARNING trong khi dữ liệu còn tốt. F1 có đồng thời mất frame và vào FAULT. |
| 19 | Lệch | Có xử lý cảnh báo khẩn, nhưng `0x050` đang dùng DLC 8 có CRC, trong khi C.6.2 yêu cầu DLC 2. Thiếu phép đo đến tiếp điểm ≤20 ms và thời gian nhả relay ≤5 ms. |
| 20 | Một phần | BMU có timeout `0x120` 1.500 ms. Thiếu bản ghi ngừng riêng luồng môi trường trong khi `0x110` vẫn hợp lệ. |
| 21 | Lệch | FAULT đỏ, ACTIVE xanh lá hoạt động theo mã. PRECHARGE đang nháy xanh lá trong khi đặc tả yêu cầu nháy xanh dương. Cảnh báo nhiệt demo nháy đỏ cũng khác quy ước WARNING vàng. Chưa đo độ trễ ≤100 ms. |
| 22 | Lệch | OLED có thông báo CAN LOST. CMU hiện chờ **300 ms** mới đánh dấu dữ liệu cũ, trong khi đặc tả dành mốc **250 ms** để màn hình kịp cập nhật trong 300 ms. |
| 23 | Lệch | JSON có trạng thái, cờ, TEC/REC. Firmware phát định kỳ **500 ms**, đặc tả yêu cầu **100 ±5 ms** và thêm một dòng ngay khi đổi trạng thái. |
| 24 | Lệch | Trường SOC của `0x200` được gán `0xFF`. Đặc tả yêu cầu nội suy từ cell thấp nhất, 3,00 V → 0%, 4,20 V → 100%; vị trí tín hiệu cũng khác. |
| 25 | Một phần | Đã vượt mức tối thiểu 5 dạng kích thích lặp 10 lượt trên bàn. Bộ mười kịch bản thiết kế còn F2, F3 và khác biệt F7/F9. Một số lượt đã kiểm tra phản ứng logic nhưng chưa đo hạn thời gian. |
| 26 | Một phần | Số unit test và kết quả vượt ngưỡng ≥15 đạt 100% trong các bộ đã chạy. Chưa có hồ sơ xác nhận đạt trước G3, và mã Uxx cũ không trùng nội dung Uxx của v2.4. |
| 27 | Một phần | Có kiểm tra tích hợp hai board, pytest và JUnit. Cần gắn kết quả từng ca với **nội dung** I01–I14 bản v2.4; 11 phép pytest đọc log không chứng minh 11 ca độc lập đạt mọi tiêu chí. |
| 28 | Một phần | Có API Can, DET, cấu hình và kiểm thử host/loopback. Cần đối chiếu chữ ký, mã dịch vụ, sai lệch đã chấp nhận và ca DET vào cùng bảng truy vết v2.4. Ở phần thanh ghi, C.7.1 ghi `MAXMB = 11`, còn [Flex_Init](../BMU_CAN_44/src/Can_FlexCan.c) ghi `MAXMB = 31`. |
| 29 | Một phần | Có bảng HRH/HTH, nhưng số phần tử cấu hình cố định, đường RTR gắn handle 8 và CanIf giới hạn ID PDU phát 5–7. Chưa có minh chứng thêm một message chỉ bằng sửa bảng. |
| 30 | Khớp cấu hình | Mô hình dùng bốn biến trở giả lập cell với nguồn logic 3,3/5 V và hai ECU. Chưa đo độc lập điện áp tại từng điểm cấp nguồn trong lượt đánh giá này. |
| 31 | Thiếu số liệu | Mức trần chi phí còn trống trong đặc tả. Cần BOM có giá và hai nhà cung cấp trong nước cho từng linh kiện. |
| 32 | Thiếu số liệu | Cần biên bản có ngày của G1/G2/G3 và demo. Các log tháng 12 chứng minh kết quả kỹ thuật tại lúc chạy. |
| 33 | Thiếu số liệu | Cần biên bản bấm giờ lắp mạch trong ≤30 phút với bộ dây dùng cho demo. |

Nguồn đối chiếu trên STM32 gồm [ADC](../STM32_Projects/STM32_LED_CAN/Core/Src/cell_adc.c), [SHT35/OLED](../STM32_Projects/STM32_LED_CAN/Core/Src/cmu_i2c.c), [CAN và đồng hồ RTT](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c), [định dạng khung](../STM32_Projects/STM32_LED_CAN/Core/Inc/thermal_can.h). Phía BMU có [logic bảo vệ](../CAN_LED_Demo/s32k144/protection.c), [lịch chạy, RGB, SOC và callback](../CAN_LED_Demo/s32k144/temperature.c), [UART](../CAN_LED_Demo/s32k144/console.c) và [bảng CAN](../BMU_CAN_44/src/Can_Cfg.c).

## Hai phép kiểm trực tiếp bằng mã C trên host

1. Với bốn cell 3,700 V, counter 0 và ID `0x110`, C.6.3 cho vectơ `70 00 8C CA A8 8C CA A8`. Gọi `CellCan_Pack` và `ThermalCan_Crc` trong firmware hiện tại cho `A8 CA 8C A8 CA 8C 00 09`. Đưa vectơ tài liệu vào `BmsCan_Accept` được **false**. Cả hai ECU và DBC đang đồng thuận với phiên bản firmware. Bản v2.4 đặt CRC ở byte 0, counter ở nửa thấp byte 1, dùng Intel và hai byte Data ID. Firmware đặt counter ở byte 6, CRC ở byte 7, dùng byte thấp của ID và bộ tham số CRC khác. Khác biệt còn xuất hiện ở `0x210` (DLC 8 so với 4) và `0x300` (RTR/data 0/8 so với 4/4). [DBC](../CAN_LED_Demo/BMS_4cell.dbc) · [Hàm mã hóa và xác thực](../STM32_Projects/STM32_LED_CAN/Core/Inc/thermal_can.h)
2. Gọi `Protection_Cells` ba lần, C1 = 4.300 mV, các cell còn lại 3.400 mV, counter lần lượt 0, 0 lặp, 1. Kết quả chấp nhận là **1, 0, 1**. Sau mẫu thứ ba `voltageTrip` vẫn **0**. Theo Req 9, hai mẫu hợp lệ cùng vượt ngưỡng phải chốt quá áp dù ở giữa có một mẫu bị loại. [Hàm xử lý điện áp](../CAN_LED_Demo/s32k144/protection.c)

## Điều kiện bàn giao

1. **Chốt phiên bản giao thức với nhóm.** Đồng bộ hai ECU, DBC và vectơ U17 theo cùng một phiên bản. Ghi vào sơ đồ đấu dây thực tế việc dùng PTE5/PTE4 trên J6 và PB9/PB8 trên STM32. C.5 của v2.4 dùng PTB1/PTB0 trên J4 và PA12/PA11; C.12 đã nêu PTE5/PTE4 là phương án dự phòng. TR7 còn yêu cầu bộ lọc STM32 danh sách 16 bit, firmware đang dùng danh sách 32 bit.
2. **Sửa và khóa bằng test các sai khác hành vi.** Ưu tiên Req 9 và 18, lịch bus-off, SOC, UART, OLED và màu PRECHARGE. Ghi phạm vi chấp nhận RGB thay quạt và contactor mô phỏng vào phiên bản tài liệu dùng để chấm.
3. **Hoàn thành các phép đo ở C.13.** Ưu tiên ADC đối chứng, RTT, chu kỳ/tải bus, mất riêng `0x120`, ngắt SHT35 thật, ca F2/F3, chạy danh định 30 phút. Mỗi chỉ tiêu thời gian cần ít nhất 10 lượt, giá trị lớn nhất, trung bình và log gốc có chung mốc thời gian. Nếu nhóm chỉ bàn giao bản mô phỏng, ghi rõ tín hiệu nào đại diện cho contactor và giới hạn kết luận của phép đo đó.
4. **Chốt hồ sơ nộp.** Điền phiếu C.13 đang để trống cột số đo, ánh xạ U/I/F theo nội dung v2.4, bổ sung giá linh kiện, mốc tiến độ và thời gian lắp. Ví dụ, v2.4 đặt I08 là bus-off và I09 là ACK error; báo cáo bàn cũ dùng I12 và I11 cho các nội dung tương ứng. Trong thư mục bàn giao `FPT_BMS` chưa thấy slide 15–20 trang và video demo có thể nhận diện là bản nộp cuối.
