# Bàn giao firmware BMS bốn cell · 10/12/2026

## Project thực sự chạy trên hai board

| Board | Project, đầu vào build | Ảnh Flash và nhận dạng |
|---|---|---|
| S32K144EVB | [CAN_LED_Demo](.), target `s32-temperature`, [temperature.c](s32k144/temperature.c). Startup, device header và linker lấy từ [S32K144_Button_RGB](../S32_Projects/S32K144_Button_RGB). FlexCAN0 và cấu hình mailbox lấy từ [BMU_CAN_44](../BMU_CAN_44). | [s32-temperature.elf](../firmware_verified/s32-temperature.elf) · SHA-256 `6a22beb11881085566441fa30af94d3635630ed64e4304f8074ba5547479e404` · OpenSDA `0F784E04`, đã đọc lại 7 vùng Flash, 36.744 byte. |
| STM32F103C8 | Project CubeIDE [STM32_Projects/STM32_LED_CAN](../STM32_Projects/STM32_LED_CAN), [Core/Src/main.c](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c), cấu hình Debug. | [STM32_LED_CAN.elf](../firmware_verified/STM32_LED_CAN.elf) · SHA-256 `115ce4aaf169b1b80504a92c3ff27dc1fa33058d8a80e0bcef26e558fd195ba2` · ST-LINK xác minh ảnh ở `0x08000000`. |

## Thử trên mạch hiện tại

1. Chọn `adc` hoặc reset STM32. Bốn con chạy B10K nối PA0, PA1, PA2, PA3 tương ứng C1–C4. Mỗi chân nhận 0–3,3 V. STM32 lấy trung bình 8 mẫu 12 bit mỗi kênh, quy đổi tuyến tính 2,500–4,300 V và gửi bốn giá trị trong cùng một frame. SHT35 và OLED dùng PB6/SCL, PB7/SDA. CAN trên bàn thử dùng **PB8/RX, PB9/TX** của STM32 (bxCAN remap), **PTE4/RX, PTE5/TX** của S32K144. Đây là lựa chọn khác với PA11/PA12 trong TR10 của tài liệu. [Sơ đồ biến trở](so-do-4-bien-tro-b10k-stm32.drawio) · [Cấu hình chân STM32](../STM32_Projects/STM32_LED_CAN/Core/Src/stm32f1xx_hal_msp.c) · [Cấu hình chân S32](../BMU_CAN_44/src/Board.c)
2. Chỉnh bốn giá trị gần 3,40 V, chênh < 50 mV. Khi hết lỗi và dữ liệu tốt liên tục 2 s, nhấn **SW3** nếu đang FAULT. **SW2** ở STANDBY cho phép tiền nạp trong 500 ms rồi vào ACTIVE. Ở nhiệt độ ≤ 28 °C và độ ẩm bình thường, LED xanh dương trong STANDBY và xanh lá trong ACTIVE.
3. Tăng riêng C2. Khi C2 cao hơn cell thấp nhất > 100 mV, BMU đặt bit 1 để yêu cầu cân bằng C2; OLED đánh dấu `*` cho cell nhận lệnh khi contactor đang đóng. Trên 4,150 V là cảnh báo cao áp. Hai mẫu liên tiếp của cùng cell trên 4,250 V hoặc dưới 2,800 V làm LED đỏ liên tục, chốt FAULT và mở contactor mô phỏng. Đưa cả bốn về khoảng 3,40 V, đợi hồi phục, nhấn SW3 rồi SW2 nếu muốn chạy tiếp.
4. Trên 28 °C là cảnh báo demo, LED nháy đỏ. Trên 55 °C là ngưỡng ngắt, LED đỏ liên tục. BMU chỉ cho phục hồi lỗi quá nhiệt khi xuống dưới 50 °C. Nhu cầu làm mát tính từ 30% ở 35 °C đến 100% ở 45 °C, tối thiểu 50% khi cảnh báo ngưng tụ và 100% trong FAULT. Xem trường `fan` ở UART hoặc byte 3 của `0x200`. LED biểu diễn trạng thái, còn `closed` và dòng `SIM RELAY` biểu diễn contactor.

## File thay đổi và đường đi của bản tin

| Project | File | Vai trò |
|---|---|---|
| STM32_LED_CAN | [cell_adc.c](../STM32_Projects/STM32_LED_CAN/Core/Src/cell_adc.c), [cell_adc.h](../STM32_Projects/STM32_LED_CAN/Core/Inc/cell_adc.h) | Bốn kênh ADC thật và các kích thích kiểm thử. Chế độ nguồn thật là `adc`. |
| STM32_LED_CAN | [main.c](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c), [STM32_LED_CAN.ioc](../STM32_Projects/STM32_LED_CAN/STM32_LED_CAN.ioc) | bxCAN truyền lại tự động, lọc và xử lý CAN, thống kê thời gian, điều khiển các bài thử. |
| STM32_LED_CAN | [cmu_i2c.c](../STM32_Projects/STM32_LED_CAN/Core/Src/cmu_i2c.c), [cmu_i2c.h](../STM32_Projects/STM32_LED_CAN/Core/Inc/cmu_i2c.h), [cmu_console.c](../STM32_Projects/STM32_LED_CAN/Core/Src/cmu_console.c), [cmu_console.h](../STM32_Projects/STM32_LED_CAN/Core/Inc/cmu_console.h) | SHT35 lấy mẫu cục bộ mỗi 100 ms để phát báo động sớm; `0x120` vẫn 500 ms. OLED hiển thị lỗi, nguồn ADC/SIM và cell được yêu cầu cân bằng. USART1 nhận tên chế độ qua PA9/TX, PA10/RX. |
| Hai ECU | [thermal_can.h](../STM32_Projects/STM32_LED_CAN/Core/Inc/thermal_can.h), [BMS_4cell.dbc](BMS_4cell.dbc) | Đóng gói, CRC-8 SAE J1850, bộ đếm 0–14 và đồng bộ lại. DBC mô tả tám ID thực dùng. |
| CAN_LED_Demo | [temperature.c](s32k144/temperature.c), [protection.c](s32k144/protection.c), [protection.h](s32k144/protection.h) | Từ `CanIf_RxIndication` đến bảo vệ, tính điểm sương, chốt lỗi và RGB. `CanIf_Transmit` gửi `0x200` (100 ms), `0x210` (500 ms) và phản hồi `0x7E8`. `Can_Ext_SendRemote` hỏi thông tin qua `0x300`. |
| CAN_LED_Demo và BMU_CAN_44 | [build.py](build.py), [CanIf_Stub.c](../BMU_CAN_44/src/CanIf_Stub.c), [console.c](s32k144/console.c), [console.h](s32k144/console.h) | Cả driver độc lập và ứng dụng BMS dùng chung hàm định tuyến Tx của CanIf. BMU cung cấp callback riêng. OpenSDA xuất trạng thái và nhận lệnh. |
| Công cụ | [flash_s32.py](flash_s32.py), [set-cell-mode.ps1](set-cell-mode.ps1), [các test ứng dụng](tests), [verify.py](../BMU_CAN_44/verify.py), [loopback_ram.gdb](../BMU_CAN_44/tests/loopback_ram.gdb) | Nạp có đọc lại Flash, chọn kích thích từ ST-LINK, đo thời gian, lặp lỗi trên bus thật và chạy Unity driver trong SRAM của S32. |

`0x050` là cảnh báo khẩn. `0x110` mang bốn cell 12 bit theo thứ tự C1–C4, offset 1000 mV. `0x120` mang nhiệt độ và độ ẩm. Trong `0x200`, byte 2 bằng `0xFF` khi SOC chưa có số đo. Trong `0x210`, bốn bit thấp của byte 0 ứng với C1–C4, mặt nạ bằng 0 khi contactor mở. Ô `balance` của JSON là mặt nạ BMU tính từ điện áp. Để xem lệnh đã đến CMU, đọc `requestedBalance` ở STM32. [Ma trận CAN](BMS_4cell.dbc)

## Lệnh build, nạp và test

Chạy PowerShell tại thư mục gốc repo. Khi dùng ST-LINK hoặc OpenSDA từ dòng lệnh, kết thúc phiên Debug đang giữ probe. Cho phép bài test dùng COM8 độc quyền. Cả hai script thử lỗi và thời gian đều đưa CMU về `adc` khi kết thúc.

```powershell
python CAN_LED_Demo/build.py s32-temperature
python CAN_LED_Demo/flash_s32.py --probe 0F784E04

$ide = 'C:/ST/STM32CubeIDE_2.2.0/STM32CubeIDE'
$ws = Join-Path $env:TEMP ('bms-build-' + [guid]::NewGuid())
& "$ide/headless-build.bat" -data $ws -import "$PWD/STM32_Projects/STM32_LED_CAN" -cleanBuild STM32_LED_CAN/Debug
$prog = (Get-ChildItem "$ide/plugins/*cubeprogrammer*/tools/bin/STM32_Programmer_CLI.exe" | Select-Object -Last 1).FullName
& $prog -c port=SWD mode=UR -w STM32_Projects/STM32_LED_CAN/Debug/STM32_LED_CAN.elf -v -rst

python BMU_CAN_44/verify.py host
python BMU_CAN_44/verify.py loopback-ram
gcc -std=c11 -Wall -Wextra -Werror -ISTM32_Projects/STM32_LED_CAN/Core/Inc CAN_LED_Demo/tests/test_cell_can.c -o "$env:TEMP/bms-four-codec.exe"
& "$env:TEMP/bms-four-codec.exe"
gcc -std=c11 -Wall -Wextra -Werror -ISTM32_Projects/STM32_LED_CAN/Core/Inc CAN_LED_Demo/tests/test_protection.c CAN_LED_Demo/s32k144/protection.c -lm -o "$env:TEMP/bms-four-tests.exe"
& "$env:TEMP/bms-four-tests.exe"

# Tests Python dùng cantools, pytest và pyserial
python -m pytest -q CAN_LED_Demo/tests/test_wire_format.py --junitxml=CAN_LED_Demo/build/s32-temperature/wire-format.xml
.\CAN_LED_Demo\set-cell-mode.ps1 balanced
python CAN_LED_Demo/tests/test_boot_uart.py --port COM8 --probe 0F784E04
.\CAN_LED_Demo\tests\test-bms-bus.ps1 -Port COM8 -Repetitions 10
.\CAN_LED_Demo\tests\test-can-timing.ps1
```

Chọn riêng một chế độ bằng `.\CAN_LED_Demo\set-cell-mode.ps1 <tên>`. Các lựa chọn gồm `adc`, `balanced`, `charge`, `discharge`, `hot`, `humid`, `missing`, `crc`, `replay`, `invalid`, `short`, `sensor`, `alarm`, `listen`, `rtt`. Chế độ `listen` tự trở về ADC sau 2 s. Các tên tương tự dùng được qua USART1 của STM32, 115200 8N1. Trên OpenSDA của S32 dùng lệnh viết hoa `STATUS`, `START`, `RESET`.

## Breakpoint và Expressions

| Board | Breakpoint | Biến RAM |
|---|---|---|
| S32 | `CanIf_RxIndication`, sau `++BmuCells.rxCount` | `BmuCells.millivolts`, `BmuCells.data`, `BmuCells.lastRxMs`, `BmuCells.rxCount`. Tại callback xem thêm `mb->CanId`, `mb->Hoh`, `pdu->SduLength`. |
| S32 | `Protection_Tick`, `updateWarning` | `Pack.state` (2 STANDBY, 3 PRECHARGE, 4 ACTIVE, 5 WARNING, 6 FAULT), `Pack.flags`, `Pack.latched`, `Pack.contactorClosed`, `Pack.balanceMask`, `Pack.fanPercent`, `Thermal.color`. |
| S32 | `CanIf_TxConfirmation`, `CanIf_ControllerBusOff`, `CanIf_ControllerModeIndication` | `handle` là swPduHandle tại callback. Xem thêm `Can_State.tx[5].swPduHandle`, `Can_State.tx[5].pending`, `Thermal.txConfirmed`, `Thermal.mode`, `Thermal.busOff`, `lastTec`, `lastRec`, `lastErrorState` và `restartAttempts`. |
| STM32 | `publishCells`, `pollBmu`, `CmuI2c_SetStatus` | `CellSimMode`, `CmuCells.raw`, `CmuCells.pinMv`, `CmuCells.cellMv`, `CellTxMv`, `Peer_Rx200`, `requestedBalance`, `BenchStats`. |

Trên S32DS, mở **Window → Show View → Expressions**, thêm tên biến sau khi nạp đúng ELF. Giá trị `can` trong JSON là 0 active, 1 passive hoặc 2 bus-off. Khi đo chu kỳ và timeout, để CPU chạy liên tục; breakpoint làm dừng lịch 1 ms.

## Ma trận nghiệm thu

| Yêu cầu | API/file | Test | Môi trường | Kết quả | Log |
|---|---|---|---|---|---|
| Khôi phục hai ECU | `build.py s32-temperature`, `STM32_LED_CAN/Debug` | Clean build, link, nạp, verify | Hai MCU thật | ĐẠT. STM32 build 0 lỗi, 0 cảnh báo. S32 khớp từng vùng Flash | [Build S32](build/s32-temperature/build.log), [build STM32](build/s32-temperature/build-stm32.log), [S32](build/s32-temperature/flash-and-startup.log), [STM32](build/s32-temperature/flash-stm32.log) |
| FR1/FR2, FR6 | `CellCan_Pack/Unpack`, `BmsCan_Accept`, `Protection_Cells/Env` | U17–U20, J1850 check 0x4B, đủ 4096 mã mỗi kênh, 12 kiểm tra DBC | Host C, pytest/cantools | ĐẠT trên các vector, ngưỡng và chuỗi lỗi đã chạy | [Log C](build/s32-temperature/host-app.log), [JUnit DBC](build/s32-temperature/wire-format.xml) |
| Khởi động và tiền nạp | `Protection_Tick`, `Console_Keys` | I01, I02 | Bus hai board, UART | ĐẠT. STANDBY tại tick 500 ms. PC nhận ACTIVE sau lệnh START 601,6 ms | [Log UART](build/s32-temperature/flash-and-startup.log) |
| FR3, FR4, FR8 | `Protection_Cells/Env/Tick`, `0x210` | I05–I07, I13, thấp áp | Hai board, kích thích từ CMU | ĐẠT chức năng quá áp, thấp áp, 60 °C, 90 %RH và chốt lỗi. RESET khi còn lỗi giữ FAULT; RESET sau hồi phục đưa về STANDBY | [Log bus](build/s32-temperature/four-cell-hil.log) |
| FR7, FR13 | `Can_GetControllerErrorState`, TEC/REC và UART | I11/F1 | Hai board, bxCAN ở silent | Đã thấy error passive, TEC 128, BMU chốt FAULT, mở contactor khi mất bản tin | [Log UART](build/s32-temperature/four-cell-hil.log) |
| FR5/FR6/FR11/FR12 | `Protection_Tick`, luồng E2E, `0x050`, bộ tạo lỗi CMU | F1 và F4–F10 | CAN vật lý; lỗi cảm biến được tạo trong CMU | ĐẠT chức năng ở 10 lượt của mỗi kịch bản; kiểm tra BMU chốt đúng cờ và mở contactor. F7 dùng 1.000 mV, mức thấp nhất biểu diễn được trong PDU; 0 mV ở bảng kịch bản nằm ngoài miền mã hóa. | [Bản ghi hai board](build/s32-temperature/four-cell-hil.log), [JUnit kiểm tra bản ghi](build/s32-temperature/hil-record.xml) |
| FR14, tải bus | `0x110/120/200/210` | 24 frame/s × 135 bit ÷ 500.000 bit/s | Tính theo giao thức ở mục 5.5 | Khoảng 0,65% khi chạy bình thường, dưới 5% theo phép tính. Tải thực đo bằng máy phân tích **CHƯA CHẠY** | [Ma trận chu kỳ](BMS_4cell.dbc), tài liệu nhóm (FPT_BMS.pdf, tài liệu nghiệm thu cũ) |
| FR10 | `BMU_CAN_44/src/Can.c`, `Can_FlexCan.c` | Unity, bốn cấu hình DET/version; Tx đang chờ khi bus-off, callback một lần, TEC/REC, DeInit/Init | Host mô hình thanh ghi | ĐẠT 26/26 ở mỗi cấu hình | [Host Unity](../BMU_CAN_44/build/host.log) |
| I10/F3, I12/F2 | Mất quyền phát kéo dài; bus-off vật lý và phục hồi | Theo mục 7.4 | Bus thật | **CHƯA CHẠY**. Bàn hiện tại có hai ECU, chưa có thiết bị tạo lỗi có kiểm soát. F1 đạt error passive; lần đo đó không ghi nhận bus-off | Phạm vi kiểm thử (FPT_BMS.pdf, tài liệu nghiệm thu cũ) |
| I14/F9, FR1/FR2, FR9 | SHT35; ADC; SSD1306 | Rút cảm biến thật; đối chứng từng kênh với đồng hồ và nhiệt kế; quan sát LED/OLED trực tiếp | Bàn đo | **CHƯA CHẠY** các thao tác vật lý này trong lượt bàn giao. Chế độ `sensor` đã kiểm tra xử lý dữ liệu lỗi qua CAN; RAM OLED và GPIO cho phép kiểm tra phần mềm hiển thị | [Script hai board](tests/test-bms-bus.ps1) |

Ngưỡng và thời gian trong bảng áp dụng cho mô hình dùng biến trở. Nhóm dùng RGB và contactor mô phỏng theo cấu hình phần cứng hiện tại. USB-TTL riêng cho USART1 STM32, hoạt động của quạt/relay vật lý và phép đo từ lúc nhiệt độ vật lý đi qua 55 °C đến lúc ngắt còn **CHƯA CHẠY**. Mốc 28 °C phục vụ trình diễn; mốc ngắt quá nhiệt là 55 °C. Yêu cầu gốc, mục 6.6 và 7.4 (FPT_BMS.pdf, tài liệu nghiệm thu cũ)

Trong lượt 8, PC hết thời gian chờ một dòng JSON hoàn chỉnh khi chuyển về STANDBY. Đã mở lại cổng, chạy lại các lượt 8–10 trên cùng hai bản Flash và lưu cả lần gián đoạn. Script thu hiện đọc theo từng đoạn, ghép dòng và mở lại COM khi mất dữ liệu. `test_hil_record.py` kiểm tra các bản ghi đã thu; số assertion pytest không cộng vào số lần chạy board.
