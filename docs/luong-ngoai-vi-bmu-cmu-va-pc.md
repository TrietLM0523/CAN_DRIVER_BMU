# Luồng ngoại vi của hệ thống BMS bốn cell

**STM32F103 (CMU)** đọc bốn biến trở và SHT35, phát số đo qua CAN và vẽ OLED. **S32K144 (BMU)** nhận dữ liệu, quyết định trạng thái bảo vệ, điều khiển RGB và gửi trạng thái trở lại STM32. **App PC** nhận bản tin chẩn đoán qua OpenSDA của BMU và gửi lệnh thử tới CMU qua USB–UART. Tài liệu mô tả mã tại commit `6a3a54fb0c74` và trích riêng các lần quan sát trên bàn. Hai điểm vào là [main của STM32](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L247) và [main của S32K144](../CAN_LED_Demo/s32k144/temperature.c#L180). Chi tiết về từng API nằm trong [Thiết kế và sử dụng CAN Driver TV1](thiet-ke-va-su-dung-can-driver-tv1.md).

## 1. Các kết nối và chiều dữ liệu

```mermaid
flowchart LR
    POT["4 biến trở"] -->|"4 điện áp analog"| ADC["STM32 ADC1 + DMA1"]
    SHT["SHT35"] <-->|"I2C1"| CMU["STM32F103 / CMU"]
    ADC -->|"4 giá trị mV giả lập"| CMU
    CMU -->|"I2C1"| OLED["OLED SSD1306"]
    CMU <-->|"bxCAN và transceiver"| BUS["CANH / CANL"]
    BUS <-->|"transceiver và FlexCAN0"| BMU["S32K144 / BMU"]
    KEY["2 nút trên EVB"] -->|"GPIO"| BMU
    BMU -->|"GPIO"| LED["RGB trên EVB"]
    CMU <-->|"USART1 qua USB–UART"| PC["App PC"]
    BMU <-->|"LPUART1 qua OpenSDA"| PC
```

| Ngoại vi | Chân, kiểu giao tiếp và bên chủ động | Nơi thể hiện trong mã |
|---|---|---|
| Bốn biến trở giả lập cell | Bốn con chạy lần lượt vào STM32 PA0, PA1, PA2, PA3. ADC1 quét kênh 0–3. DMA1 Channel 1 chuyển kết quả sang RAM. | [Cấu hình ADC và DMA](../STM32_Projects/STM32_LED_CAN/Core/Src/cell_adc.c#L42) · [Sơ đồ bốn biến trở B10K](../CAN_LED_Demo/so-do-4-bien-tro-b10k-stm32.drawio) |
| SHT35 và OLED 128×64 | STM32 làm I²C master. Cả hai dùng chung **PB6 SCL, PB7 SDA**. Firmware chọn 400 kHz, địa chỉ 7 bit mặc định SHT35 `0x44`, SSD1306 `0x3C`. HAL nhận địa chỉ đã dịch trái một bit tại nơi gọi. | [Chân I2C1](../STM32_Projects/STM32_LED_CAN/Core/Src/stm32f1xx_hal_msp.c#L160) · [Tốc độ](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L412) · [Địa chỉ](../STM32_Projects/STM32_LED_CAN/Core/Inc/cmu_i2c.h#L7) |
| CAN giữa hai ECU | STM32 dùng CAN1 remap **PB9 TX, PB8 RX**. S32 dùng FlexCAN0 **PTE5 TX, PTE4 RX** ở ALT5. Theo bố trí nhóm sử dụng, phía S32 qua MCP2551, phía STM32 qua SN65HVD230, giữa hai transceiver là CANH/CANL. Chân MCU và timing kiểm được từ source. Tên hai module mô tả phần cứng nhóm đã lắp. | [Remap CAN1](../STM32_Projects/STM32_LED_CAN/Core/Src/stm32f1xx_hal_msp.c#L89) · [Clock và chân FlexCAN0](../BMU_CAN_44/src/Board.c#L22) · [Timing S32](../BMU_CAN_44/src/Can_Cfg.c#L3) · [Timing STM32](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L382) |
| RGB và nút trên S32 | Đỏ PTD15, xanh lá PTD16, xanh dương PTD0. LED active-low. PTC12 là đầu vào START, PTC13 là RESET của ứng dụng bảo vệ, lấy cạnh sau 25 ms ổn định. | [Tên các kênh RGB](../BMU_CAN_44/include/Board.h#L5) · [Ghi GPIO](../BMU_CAN_44/src/Board.c#L6) · [Đọc nút](../CAN_LED_Demo/s32k144/temperature.c#L108) |
| Hai cổng serial của PC | STM32 dùng USART1 **PA9 TX, PA10 RX** qua USB–UART. BMU dùng LPUART1 qua **PTC6/PTC7 ALT2** nối OpenSDA VCOM. App mở cổng ở 115200, 8N1. | [Console CMU](../STM32_Projects/STM32_LED_CAN/Core/Src/cmu_console.c#L10) · [Console BMU](../CAN_LED_Demo/s32k144/console.c#L10) · [Mở cổng trên PC](../BMS_PC/bms_pc.py#L200) |

## 2. Từ một lần xoay biến trở đến bản tin điện áp

1. **Đo chân.** Trong `publishCells` (lịch 100 ms), `CellSample_Update` gọi `CellAdc_Read`. STM32 đặt PA0–PA3 ở analog, ADC clock 9 MHz và chạy hiệu chuẩn khi cấu hình. Mỗi lần lấy số liệu, phần mềm kích tám lượt quét bốn kênh. DMA đọc `ADC1->DR` và ghi **32 kết quả 16 bit** vào `conversions[8][4]`. Code kiểm số phần tử còn lại qua `CNDTR` và có timeout 5 ms cho đợt quét. [Cấu hình](../STM32_Projects/STM32_LED_CAN/Core/Src/cell_adc.c#L42) · [Vòng lấy mẫu](../STM32_Projects/STM32_LED_CAN/Core/Src/cell_adc.c#L68)
2. **Đổi đơn vị.** Mỗi kênh được lấy trung bình và làm tròn thành `CmuCells.raw[ch]`. Firmware tính `pinMv ≈ raw × 3300 / 4095` và `cellMv ≈ 2500 + raw × 1800 / 4095`, đơn vị mV. Ví dụ đầu vào 0 → số cell 2500 mV, toàn thang → 4300 mV. Ở chế độ `adc`, `CellTxMv` dùng các giá trị cell này. Ở `balanced`, firmware thay giá trị chuẩn bị phát bằng 3400 mV mỗi cell. Cả hai chế độ đi tiếp qua cùng CAN và bộ bảo vệ BMU. [Công thức](../STM32_Projects/STM32_LED_CAN/Core/Src/cell_adc.c#L96) · [Chọn nguồn](../STM32_Projects/STM32_LED_CAN/Core/Src/cell_adc.c#L11)
3. **Truyền và tiếp nhận.** `CellCan_Pack` mã hóa mỗi cell thành 12 bit theo `mV − 1000`, ghép hai cell vào ba byte. STM32 ghi counter vào B6, CRC vào B7 và giao data frame `0x110` cho bxCAN. FlexCAN0 trên BMU nhận ở MB1. Sau khi callback kiểm DLC, HRH, ID và bộ bảo vệ chấp nhận dữ liệu, có thể xem `BmuCells.data` và `BmuCells.millivolts`. [Tạo frame](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L128) · [Codec](../STM32_Projects/STM32_LED_CAN/Core/Inc/thermal_can.h#L27) · [Nhận trên BMU](../CAN_LED_Demo/s32k144/temperature.c#L35)
4. **Quyết định.** `Protection_Cells` theo dõi min, max, độ lệch và các bit quá/thấp áp theo từng cell. Cùng một cell vượt **4250 mV** hoặc thấp hơn **2800 mV** ở hai mẫu liên tiếp được xử lý thì chốt lỗi tương ứng. Mẫu bị loại ở bước E2E xóa bằng chứng quá/thấp áp của mẫu trước trong mã hiện tại. Ngưỡng cảnh báo sớm là trên 4150 hoặc dưới 3000 mV. `Protection_Tick` cập nhật trạng thái và tiếp điểm mô phỏng. [Kiểm từng cell](../CAN_LED_Demo/s32k144/protection.c#L5) · [Máy trạng thái](../CAN_LED_Demo/s32k144/protection.c#L75)

**Một mẫu tại đầu nhận để đưa lên slide.** Log bàn ghi `0x110`, HRH 1, DLC 8, dữ liệu hex **`95 89 5D 95 B9 50 05 F6`**, giải mã thành **3392 / 3397 / 3395 / 3384 mV**. Có thể tự kiểm cell đầu bằng `0x958 + 1000 = 3392`. Log cũng ghi lượt chạy liên tục khoảng 31 s với 312 bản tin cell được ứng dụng BMU nhận. Các mốc lấy lúc đặt breakpoint trong phần khác của log có dừng CPU. [Log hai board, có payload và biến ở hai đầu](../CAN_LED_Demo/build/s32-temperature/cell-voltage-bus.log)

## 3. Từ SHT35 đến RGB và OLED WARNING

1. **Giao dịch I²C của cảm biến.** `CmuI2c_Task` ưu tiên SHT35. Khoảng mỗi 100 ms, `sht35_step` gửi `24 00`, ghi nhận thời điểm bắt đầu và nhường vòng lặp. Sau ít nhất 17 ms nó đọc sáu byte gồm hai byte nhiệt, một CRC, hai byte ẩm, một CRC. Khối hợp lệ cập nhật `env.temperature_centi_c`, `env.humidity_centi_pct`, `env.updated_ms`. Lỗi giao dịch hoặc lỗi CRC được ghi vào `env.status`. CRC của cảm biến dùng đa thức `0x31`. [Đọc và kiểm mẫu](../STM32_Projects/STM32_LED_CAN/Core/Src/cmu_i2c.c#L50) · [Lệnh đo](../STM32_Projects/STM32_LED_CAN/Core/Src/cmu_i2c.c#L89) · [Phân lượt I²C](../STM32_Projects/STM32_LED_CAN/Core/Src/cmu_i2c.c#L342)
2. **CMU gửi `0x120` mỗi 500 ms theo lịch.** `packEnvironment` dùng mẫu còn mới, đóng gói nhiệt độ có dấu và độ ẩm theo đơn vị 0,01, byte cao trước. B4 mô tả tính hợp lệ, B5 đếm lỗi CRC cảm biến, B6 là counter và B7 là CRC ứng dụng. CRC ứng dụng dùng đa thức `0x1D`. Chế độ thử `hot` thay bằng 60 °C/50% RH và cũng kích thích nhánh báo động. [Đóng gói môi trường](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L84) · [Nhánh cảnh báo khẩn](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L103) · [CRC ứng dụng](../STM32_Projects/STM32_LED_CAN/Core/Inc/thermal_can.h#L45)
3. **BMU quyết định cảnh báo.** `Protection_Env` kiểm luồng, trạng thái cảm biến và khoảng giá trị. Khi mẫu hợp lệ, điều kiện demo là **T > 28,00 °C**. 28,00 °C chưa bật bit HOT. Trên 55 °C có nhánh chốt lỗi nhiệt. `updateWarning` chọn màu theo thứ tự ưu tiên bên dưới. `publishStatus` trả **trạng thái và cờ** trên `0x200`. [Giải mã và ngưỡng nhiệt](../CAN_LED_Demo/s32k144/protection.c#L48) · [Chọn RGB](../CAN_LED_Demo/s32k144/temperature.c#L120) · [Phát trạng thái](../CAN_LED_Demo/s32k144/temperature.c#L145)
4. **CMU vẽ chữ.** `pollBmu` nhận và kiểm `0x200` tại FIFO0. `CmuI2c_SetStatus` nhận độ mới, state, flags và mặt nạ cân bằng. `oled_render` chọn chuỗi hiển thị từ các giá trị này, vẽ ký tự vào framebuffer 1024 byte. `oled_step` gửi lệnh và từng khối 16 byte pixel tới SSD1306 ở các lượt còn rảnh của I²C. Nhiệt độ và độ ẩm ở phần trên màn hình lấy từ SHT35 cục bộ. Chữ `WARNING`, nguyên nhân và `CAN LOST` do STM32 dựng. [FIFO đến ứng dụng](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L196) · [Dựng hình](../STM32_Projects/STM32_LED_CAN/Core/Src/cmu_i2c.c#L197) · [Gửi OLED](../STM32_Projects/STM32_LED_CAN/Core/Src/cmu_i2c.c#L264)

| Điều kiện theo thứ tự ưu tiên của BMU | RGB trên S32 |
|---|---|
| FAULT hoặc có cờ lỗi cảm biến | Đỏ liên tục |
| Còn cờ HOT và chưa rơi vào nhánh trên | Đỏ nhấp nháy, nửa chu kỳ 250 ms |
| Có cờ cảnh báo khác | Đỏ + xanh lá, nhìn thành vàng |
| ACTIVE, không có cờ | Xanh lá |
| PRECHARGE, không có cờ | Xanh lá nhấp nháy |
| SELF_CHECK hoặc STANDBY, không có cờ | SELF_CHECK xanh dương nhấp nháy, STANDBY xanh dương liên tục |

Vì vậy cùng một nhiệt độ dưới 28 °C, màu còn phụ thuộc state và các lỗi điện áp đã chốt. Cờ đã chốt được giữ tới khi đạt điều kiện phục hồi và RESET. Trên STM32 còn có một LED riêng ở PC13, mặc định đảo trạng thái khi nhận được `0x200` hợp lệ. [Quyết định RGB](../CAN_LED_Demo/s32k144/temperature.c#L120) · [Điều kiện xóa lỗi](../CAN_LED_Demo/s32k144/protection.c#L75) · [LED nhận trên STM32](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L196)

## 4. Những gì thật sự đi trên CAN

Hai đầu chọn **Classical CAN, ID chuẩn 11 bit, 500 kbit/s, điểm lấy mẫu danh định 87,5%**. Bảng dưới dùng cách đóng gói đang build. B0 là byte đầu payload. Trên các luồng định kỳ, firmware dùng counter 0–14 và CRC cuối payload với init/XOR cuối `FF/FF`, đưa byte thấp của ID vào phép tính. Bộ thu đồng bộ ở mẫu tốt đầu tiên. Sau đó chỉ chấp nhận bước +1, frame sai thứ tự nhưng có CRC đúng trở thành mốc để kiểm frame sau. [Bộ mã hóa/kiểm tra chung](../STM32_Projects/STM32_LED_CAN/Core/Inc/thermal_can.h#L53) · [DBC của phiên bản hiện tại](../CAN_LED_Demo/BMS_4cell.dbc)

| Hướng, ID | Khi phát và dữ liệu ứng dụng | Đầu còn lại làm gì? |
|---|---|---|
| CMU → BMU `0x110` | 100 ms theo lịch, bốn cell ở B0–B5, counter/CRC ở B6/B7. DLC 8 trong chế độ bình thường. | HRH 1, kiểm dữ liệu và xử lý điện áp. [CMU phát](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L103) · [BMU nhận](../CAN_LED_Demo/s32k144/temperature.c#L35) |
| CMU → BMU `0x120` | 500 ms, DLC 8, nhiệt và ẩm ở B0–B3, trạng thái/lỗi cảm biến ở B4–B5. | HRH 2, xử lý nhiệt, ẩm, nguy cơ ngưng tụ và nhu cầu làm mát. [CMU phát](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L84) · [BMU xử lý](../CAN_LED_Demo/s32k144/protection.c#L48) |
| CMU → BMU `0x050` | Theo sự kiện khẩn mới, DLC 8, B0 chứa nguyên nhân SENSOR/HOT, B6/B7 chứa counter/CRC. | Nhánh riêng HRH 0 kiểm CRC, counter và mặt nạ nguyên nhân rồi chốt FAULT. [CMU phát](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L103) · [BMU xử lý](../CAN_LED_Demo/s32k144/temperature.c#L35) |
| BMU → CMU `0x200` | 100 ms, DLC 8. B0 state, B1 cờ, B2 SOC cố định `0xFF`, B3 phần trăm làm mát, B4 TEC, B5 REC, B6 counter, B7 CRC. | CMU cập nhật `Peer_Rx200` và độ mới của trạng thái. Tuổi dữ liệu đạt 300 ms hoặc lỗi luồng thì trạng thái hiển thị hết hiệu lực. [BMU phát](../CAN_LED_Demo/s32k144/temperature.c#L145) · [CMU kiểm độ mới](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L311) |
| BMU → CMU `0x210` | 500 ms, DLC 8. B0 chỉ mang mặt nạ cân bằng khi contactor mô phỏng đóng. | CMU lưu bốn bit yêu cầu, dùng dấu * cho cell tương ứng trên OLED khi trạng thái cho phép. [BMU phát](../CAN_LED_Demo/s32k144/temperature.c#L167) · [CMU nhận](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L224) · [Điều kiện hiển thị](../STM32_Projects/STM32_LED_CAN/Core/Src/cmu_i2c.c#L354) |
| BMU ⇄ CMU `0x300` | BMU hỏi bằng RTR DLC 0, CMU trả data DLC 8 với `01 00 00 04 35 00 00 00`. | BMU đặt `Pack.info` theo B3 bằng 4. Đây là tiện ích remote riêng của nhóm. [Gửi RTR](../BMU_CAN_44/src/Can_Ext.c#L21) · [STM32 trả lời](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L239) · [BMU kiểm thông tin](../CAN_LED_Demo/s32k144/temperature.c#L67) |
| CMU → BMU `0x7E0`, BMU → CMU `0x7E8` | Trong chế độ `rtt`, CMU phát token và timestamp. BMU echo payload DLC 8. | CMU kiểm token, timestamp và cập nhật `BenchStats`. Khoảng đo của code tính từ lúc xếp yêu cầu đến lúc ứng dụng đọc phản hồi. [CMU phát probe](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L172) · [BMU echo](../CAN_LED_Demo/s32k144/temperature.c#L35) |

## 5. Máy trạng thái, đầu ra mô phỏng và app PC

**Luồng điều khiển của BMU.** Sau INIT và SELF_CHECK, BMU vào STANDBY khi có thông tin CMU, mẫu cell và môi trường còn mới, cảm biến hợp lệ. START từ nút hoặc console đưa vào PRECHARGE. Sau 500 ms, state thành ACTIVE hoặc WARNING. Nếu phát hiện điều kiện lỗi, BMU chuyển FAULT và chốt nguyên nhân. Ngưỡng mất dữ liệu tính từ **mẫu được chấp nhận gần nhất** là 300 ms cho cell và 1500 ms cho môi trường, với thời gian chờ tự kiểm ban đầu 2 s. Để RESET về STANDBY, lỗi đang gây chốt phải hết, dữ liệu đủ tốt và liên tục ổn định thêm 2 s. [Protection_Tick](../CAN_LED_Demo/s32k144/protection.c#L75) · [Gộp phím thật và lệnh console](../CAN_LED_Demo/s32k144/temperature.c#L120)

| Đại lượng có trên demo | Ý nghĩa khi viết báo cáo |
|---|---|
| `Pack.contactorClosed` / JSON `closed` | Trạng thái **contactor mô phỏng**, đóng ở ACTIVE/WARNING. OLED suy chữ OPEN/CLOSED từ state nhận được. [Logic](../CAN_LED_Demo/s32k144/protection.c#L75) · [OLED](../STM32_Projects/STM32_LED_CAN/Core/Src/cmu_i2c.c#L197) |
| `Pack.fanPercent` / JSON `fan` | Lệnh làm mát do thuật toán tính. FAULT đặt 100%. Đầu ra nhìn thấy trên bàn là LED RGB theo trạng thái/cảnh báo. Phần trăm là giá trị phần mềm, số đo tốc độ quạt và PWM vật lý **chưa có trong bằng chứng**. [Tính nhu cầu](../CAN_LED_Demo/s32k144/protection.c#L48) · [GPIO RGB](../BMU_CAN_44/src/Board.c#L16) |
| `Pack.balanceMask` / JSON `balance` | Mặt nạ yêu cầu cân bằng theo độ lệch từng cell so với cell thấp nhất, bật khi trên 100 mV và xóa khi dưới 50 mV. JSON có thể ghi mặt nạ khác 0 cả khi `closed=0`. Khi đó payload lệnh `0x210` gửi mặt nạ 0. Dấu * trên OLED biểu diễn lệnh mô phỏng. [Tính mặt nạ](../CAN_LED_Demo/s32k144/protection.c#L5) · [Đóng gói lệnh](../CAN_LED_Demo/s32k144/temperature.c#L167) |

**Hai đường serial làm hai việc khác nhau.** Trên BMU, IRQ LPUART1 đưa ký tự vào bộ đệm vòng. `Console_Keys` đọc các dòng `START`, `RESET`, `STATUS`. `Console_Service` phát JSON khoảng 500 ms/lần hoặc theo yêu cầu STATUS, gồm thời gian BMU, state, flags, closed, fan, balance, TEC, REC, trạng thái lỗi CAN và bốn mV. Trên CMU, IRQ USART1 nhận lệnh như `adc`, `balanced`, `hot`, `sensor`, `listen`. `CmuConsole_Service` cập nhật `CellSimMode` và phản hồi `OK` hoặc `ERR`. `OK` xác nhận CMU hiểu lệnh. Mẫu JSON sau đó của BMU mới cho biết hiệu ứng đã đến tầng bảo vệ. [Console BMU](../CAN_LED_Demo/s32k144/console.c#L20) · [Console CMU](../STM32_Projects/STM32_LED_CAN/Core/Src/cmu_console.c#L24)

**Đường đi trong app.** `bms_gui.py::capture` sở hữu các cổng serial trong luồng nền. `Bench.poll` ghép các phần dữ liệu đến dấu xuống dòng, phân biệt phản hồi CMU với mẫu JSON BMU. `records.decode` kiểm trường, `Report.emit` lưu sự kiện vào CSV, `Report.close` tạo báo cáo HTML. GUI chuyển kết quả về luồng Tk để hiển thị. Giá trị CAN mà PC hiển thị là chẩn đoán do BMU xuất qua UART. [Luồng GUI](../BMS_PC/bms_gui.py#L17) · [Ghép dòng serial](../BMS_PC/bms_pc.py#L53) · [Lưu CSV/HTML](../BMS_PC/records.py#L39)

## 6. Bằng chứng có thể trích nguyên số liệu

| Câu có thể đưa vào báo cáo hoặc slide | Bằng chứng và phạm vi |
|---|---|
| “Khi chọn `balanced`, CMU trả OK. BMU sau đó báo bốn cell 3400 mV.” | **Hai board và GUI.** CSV tại `bmu_ms=335151` cho thấy FAULT, cờ OV/UV còn chốt và `closed=0`. Sau lệnh `adc`, tại `335651` ms, BMU ghi **2500 / 3064 / 3345 / 4295 mV**. Đây là một phiên quan sát qua UART. [CSV gốc](../acceptance/pc-gui-uart/events.csv) · [Báo cáo phiên](../acceptance/pc-gui-uart/report.html) |
| “STM32 nhận trạng thái do BMU gửi và đã dựng dòng WARNING BALANCE trên framebuffer OLED.” | **Hai board, phiên thử bảo vệ.** Log cuối ghi nhận tại STM32 `id=0x200`, DLC 8, `count=3505` và hai dòng framebuffer `WARNING BALANCE`, `ADC  SIM RELAY OPEN`. Bằng chứng ở mức RAM và giao dịch màn hình đã ACK. Log này thuộc bản firmware ghi ở đầu log. [Log đầu nhận và framebuffer](../CAN_LED_Demo/build/s32-temperature/battery-protection.log) |
| “Đã kiểm biên 28 °C và sự khác biệt giữa nóng và mất cảm biến.” | **Hai board, phiên demo nhiệt.** Log có mẫu SHT35 thật 28,59 °C. Ba ca biên **27,99 / 28,00 / 28,01 °C** dùng giá trị chèn qua debugger vào RAM của STM32. Cờ lần lượt **0 / 0 / HOT**. [Log phần môi trường](../CAN_LED_Demo/build/s32-temperature/thermal-bus.log) |
| “Trong ca CMU listen-only, BMU ghi TEC=128, REC=0, CAN error passive và FAULT do mất liên lạc.” | **Hai ECU**, có số liệu lần 10 trong log HIL. Kết quả này chứng minh error passive. Ca tạo **bus-off vật lý** trên hai board còn thiếu log riêng. [Log listen-only](../CAN_LED_Demo/build/s32-temperature/four-cell-hil.log) |
| “Đã kiểm độc lập cách đóng gói nhiều điện áp và các nhánh bảo vệ.” | **Host C**. Test codec duyệt 4096 mã tại từng vị trí cell. Bộ test bảo vệ kiểm biên, hysteresis, latch, nút, timeout và lỗi. [Test codec](../CAN_LED_Demo/tests/test_cell_can.c) · [Test bảo vệ](../CAN_LED_Demo/tests/test_protection.c) · [Log host](../CAN_LED_Demo/build/s32-temperature/host-app.log) |

**Gợi ý trình bày.** Dùng sơ đồ mục 1 cho slide kiến trúc. Dùng một payload ở mục 2 và một dòng CSV ở mục 6 cho slide đo lường. Dùng chuỗi SHT35 → `0x120` → quyết định BMU → `0x200` → OLED cho slide cảnh báo. Khi ghi chu kỳ, dùng “cấu hình 100 ms” hoặc “cấu hình 500 ms” cho số rút từ source. Khi ghi kết quả thử, nêu rõ phiên log, điểm quan sát, dữ liệu lấy từ cảm biến hay chèn vào RAM. Các log nhiệt, điện áp, bảo vệ và GUI được thu ở các phiên khác nhau. [Lịch firmware STM32](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L303) · [Lịch firmware BMU](../CAN_LED_Demo/s32k144/temperature.c#L203) · [Phiên GUI](../acceptance/pc-gui-uart/events.csv)
