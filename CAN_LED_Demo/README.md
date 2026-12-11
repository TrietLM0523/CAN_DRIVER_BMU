# Mô phỏng bảo vệ pin trên STM32F103 và S32K144

## Firmware đang dùng với bốn biến trở B10K

| Board | Project và điểm vào | ELF cần chọn khi nạp |
|---|---|---|
| S32K144EVB, BMU | Target `s32-temperature` của [CAN_LED_Demo/build.py](build.py), hàm [main trong temperature.c](s32k144/temperature.c), driver [BMU_CAN_44](../BMU_CAN_44) | Build bằng Python để tạo `build/s32-temperature/s32-temperature.elf`. [ELF đã nghiệm thu trên board](../firmware_verified/s32-temperature.elf) |
| STM32F103, CMU | Project CubeIDE [STM32_LED_CAN](../STM32_Projects/STM32_LED_CAN), hàm [main của CMU](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c) | [Debug/STM32_LED_CAN.elf](../STM32_Projects/STM32_LED_CAN/Debug/STM32_LED_CAN.elf) |

Sau khi reset, STM32 đọc bốn con chạy theo thứ tự C1 → PA0, C2 → PA1, C3 → PA2, C4 → PA3. Hai đầu cố định của mỗi biến trở nối 3V3 và GND của STM32. Chân giữa ở khoảng 1,65 V tương ứng **3,400 V cell mô phỏng**. Chỉnh bốn giá trị trên OLED gần 3,40 V và chênh nhau dưới 0,05 V để bắt đầu demo. Nếu đang ở FAULT, đợi các luồng dữ liệu hồi phục, giữ vùng an toàn thêm 2 s, nhấn SW3 để về STANDBY rồi SW2 để vào ACTIVE. [Sơ đồ B10K trên breadboard](so-do-4-bien-tro-b10k-stm32.drawio)

Trong gói FPT_BMS, import **BMU_S32K144** vào S32DS để build và debug ứng dụng bốn cell trực tiếp. Nếu dùng dòng lệnh, chạy hai lệnh dưới đây từ gốc gói. [Chọn project và cấu hình Debug](../README.md)

```powershell
python CAN_LED_Demo/build.py s32-temperature
python CAN_LED_Demo/flash_s32.py --probe 0F784E04
```

Mở cổng OpenSDA của BMU ở **115200, 8N1**, kết thúc lệnh bằng Enter. Trên bàn thử cổng là **COM8**. `STATUS` trả JSON về bốn cell, trạng thái, contactor mô phỏng, phần trăm làm mát, TEC/REC và trạng thái lỗi CAN. `START` tương ứng SW2, `RESET` tương ứng SW3. Với bốn biến trở, dùng `.\CAN_LED_Demo\set-cell-mode.ps1 adc` để trở về đo thật sau một bài thử; reset STM32 cũng chọn lại ADC. [Hồ sơ nghiệm thu, lệnh test và biến debug](NGHIEM_THU_4_CELL.md) · [DBC tám CAN ID](BMS_4cell.dbc)

STM32 đọc PA0–PA3, gửi bốn điện áp cell trong `0x110` mỗi 100 ms và gửi số đo SHT35 trong `0x120` mỗi 500 ms. S32 kiểm tra bộ đếm, CRC, thời hạn và ngưỡng bảo vệ. Qua `0x200`, OLED nhận trạng thái và nguyên nhân từ chính BMU. Dòng `SIM RELAY OPEN/CLOSED` biểu diễn contactor bằng phần mềm. Yêu cầu của nhóm, mục 6.4–6.6 (FPT_BMS.pdf, tài liệu nghiệm thu cũ)

| Điều kiện trên bất kỳ cell nào | LED và trạng thái | Điều kiện xóa |
|---|---|---|
| Cao hơn 4,150 V hoặc thấp hơn 3,000 V | Vàng. OLED hiện `WARNING HIGH V` hoặc `WARNING LOW V` | Điện áp cao nhất < 4,100 V hoặc thấp nhất > 3,050 V tương ứng |
| Cùng cell cao hơn 4,250 V hoặc thấp hơn 2,800 V trong hai bản tin liên tiếp | Đỏ liên tục, chốt FAULT và mở contactor mô phỏng | Về vùng hồi phục, dữ liệu tốt liên tục 2 s, nhấn SW3 |
| Cell cao nhất và thấp nhất lệch trên 100 mV | Vàng, `WARNING BALANCE` | Chênh lệch < 50 mV |
| Nhiệt độ > 28 °C | Đỏ nháy theo nửa chu kỳ 250 ms; > 55 °C thì chốt FAULT và đỏ liên tục | Cảnh báo demo tắt ở ≤ 28 °C. Lỗi quá nhiệt cho phép phục hồi dưới 50 °C |
| Thiếu `0x110` trong 300 ms hoặc `0x120` trong 1,5 s sau tự kiểm | FAULT, đỏ liên tục, contactor mô phỏng mở | Khôi phục liên lạc, đủ 3 frame tốt của luồng bị mất, ổn định thêm 2 s rồi nhấn SW3 |
| STM32 mất `0x200` trong 300 ms | OLED hiện `CAN LOST` và `SIM RELAY UNKNOWN` | Nhận lại trạng thái hợp lệ |

BMU tự kiểm bằng hai bản tin đo và hỏi thông tin STM32 qua RTR `0x300`. Khi đủ dữ liệu, hệ thống ở STANDBY, contactor mở. SW2 bắt đầu tiền nạp mô phỏng 500 ms rồi đóng contactor. Khi không có cảnh báo, LED xanh dương ở STANDBY và xanh lá ở ACTIVE. LED ưu tiên lỗi đỏ, sau đó đến cảnh báo nhiệt và cảnh báo điện áp, kể cả ở STANDBY. SW3 sau khi đủ điều kiện chỉ đưa BMU về STANDBY. Nhấn SW2 một lần nữa để chạy. Cân bằng chỉ phát yêu cầu, mạch điện trở không có phần tử xả.

### Thử khi chỉ có điện trở cố định

Mặc định STM32 dùng ADC thật. Hai nhánh đảo vị trí điện trở 1 kΩ và 560 Ω tạo mức chênh đủ để hiện `WARNING BALANCE`. Dùng ST-LINK và PowerShell ở thư mục gốc repo để đổi nguồn tín hiệu khi hai board đang chạy. Các lệnh dùng bản `STM32_LED_CAN.elf` đã nạp và ghi một byte RAM. Đóng phiên Debug dùng ST-LINK trước khi chạy.

```powershell
.\CAN_LED_Demo\set-cell-mode.ps1 balanced
.\CAN_LED_Demo\set-cell-mode.ps1 charge
```

Chạy từng lệnh. Ở `balanced`, bốn cell bằng 3,400 V. Nhấn SW2 nếu muốn quan sát contactor đóng. Ở `charge`, C2 tăng 100 mV/s tới 4,300 V; ba cell còn lại giữ ở 3,400 V. Quan sát vàng rồi đỏ và contactor mở. Chạy lại `balanced`, đợi các frame tốt và 2 s ổn định rồi nhấn SW3. Dùng `discharge` để C2 giảm đến 2,500 V. Cuối buổi dùng `adc` để trở về các điện trở thật. Chuyển chế độ mô phỏng vẫn sử dụng đường CAN, CRC và thuật toán bảo vệ thật của firmware.

### Build, nạp và quan sát

- STM32CubeIDE mở [project STM32_LED_CAN](../STM32_Projects/STM32_LED_CAN), chọn **Build Project → Debug → Resume**. Nạp `STM32_Projects/STM32_LED_CAN/Debug/STM32_LED_CAN.elf`. Xem `CmuCells.cellMv` (ADC đã quy đổi), `CellTxMv` (giá trị phát), `CellSimMode` (0 ADC, 1 tăng, 2 giảm, 3 cân bằng) và `Peer_Rx200`.
- S32 dùng `python CAN_LED_Demo/build.py s32-temperature` từ gốc repo. Nạp `CAN_LED_Demo/build/s32-temperature/s32-temperature.elf` qua OpenSDA. Xem `Pack.state`, `Pack.flags`, `Pack.latched`, `Pack.contactorClosed`, `Pack.spreadMv`, `BmuCells.millivolts` và `Thermal.color`. [Ứng dụng BMU](s32k144/temperature.c) · [Thuật toán bảo vệ](s32k144/protection.c)
- Khi chạy riêng bài thử nhiệt ở phần dưới, dùng bốn cell cân bằng, BMU ở STANDBY, dưới 55 °C, để có thể quan sát riêng cảnh báo 28 °C.

Lần thử trên bus thật ghi nhận hai nhánh điện trở ở 3,125–3,660 V sau quy đổi. Khi mô phỏng C2 tăng, BMU chuyển từ contactor đóng sang mở và bật LED đỏ ở mẫu 4,270 V. Cả lỗi cao và thấp đều giữ chốt khi đưa bốn cell về 3,400 V. Trong lượt kiểm tra tự động, debugger đưa sự kiện SW2/SW3 vào sau khâu chống dội. [Log build, nạp, GPIO, CAN và OLED](build/s32-temperature/battery-protection.log)

## Mô phỏng nhiệt độ pin cạnh SHT35

Trong mô hình này, LED trên S32K144 biểu thị yêu cầu làm mát. Một lọ nước nhỏ đóng vai **pin giả**. Khi lọ ấm lên, nó làm ấm không khí quanh SHT35. Tài liệu nhóm yêu cầu đo nhiệt độ khoang pin mỗi 500 ms và đề xuất làm ấm cảm biến khi demo. Dùng số đo của SHT35 để đối chiếu với ngưỡng 28 °C của firmware. Yêu cầu đo, trang 5 (FPT_BMS.pdf, tài liệu nghiệm thu cũ) · Kịch bản demo, trang 34 (FPT_BMS.pdf, tài liệu nghiệm thu cũ)

Chuẩn bị **một lọ nhựa nắp vặn kín khoảng 30–50 mL**, nước, giá kê cách điện và nhiệt kế nếu có. Dán nhãn “PIN GIẢ” lên lọ. Với điện trở 1 kΩ ở 5 V, công suất chỉ là `P = V²/R = 25/1000 = 0,025 W`. Lọ mẫu hoạt động độc lập với nguồn, GPIO và dây CAN.

Đặt lọ thẳng đứng trên một khay khô bên cạnh breadboard. Cố định module SHT35 trên giá, hướng mặt có lỗ cảm biến về phía thành lọ, bắt đầu với khoảng hở **2–5 mm**. Giữ lỗ thông khí hở, tránh vùng nóng của bộ ổn áp và giữ cố định vị trí trong cả lượt đo. SHT35 đo không khí ngay tại chip, nên số trên OLED có thể thấp hơn nhiệt độ nước và thay đổi chậm hơn. [Hướng dẫn bố trí cảm biến của Sensirion, mục 3](https://sensirion.com/resource/user_guide/sht/design_in/#page=8)

| Pha thử | Thao tác tại bàn | Dấu hiệu đạt trên hai board |
|---|---|---|
| Bình thường | Chọn nơi có nhiệt độ nền dưới 28 °C, thuận tiện nhất khoảng 24–26 °C. Đặt lọ nước ở nhiệt độ phòng vào vị trí đánh dấu. | OLED hiển thị nhiệt độ ≤ 28,00 °C. S32 sáng xanh dương và OLED tắt chữ `WARNING`. |
| Làm ấm | Lấy lọ ra khỏi bàn điện tử, thay nước bằng nước ấm khoảng 35–40 °C, đóng nắp, lau khô rồi đặt lại vào đúng vị trí. | Khi **số đo SHT35** vượt 28,00 °C, S32 nháy đỏ và OLED hiện `WARNING`. |
| Phục hồi | Đưa lọ ra xa để cảm biến nguội tự nhiên, hoặc thay nước trong lọ bằng nước ở nhiệt độ phòng rồi đặt lại. | Khi SHT35 trở về ≤ 28,00 °C, S32 sáng xanh dương và OLED xóa `WARNING`. |

Ghi thời điểm, nhiệt độ OLED, màu LED và trạng thái chữ `WARNING` ở mỗi pha. Nếu có nhiệt kế, ghi thêm nhiệt độ nước ở một cột riêng. Nếu phòng đang ≥ 28 °C, chuyển sang nơi mát hơn để quan sát được pha phục hồi tự nhiên. Nếu pha làm ấm chưa vượt ngưỡng, kiểm tra khoảng hở và luồng gió quanh cảm biến trước khi thay đổi nhiệt độ nước. Dùng nước ấm trong lọ kín, giữ board khô và dùng vật mẫu trơ cho toàn bộ phép thử.

Khi debug, `Thermal.temperatureCentiC` là số đo theo 0,01 °C, `Thermal.warning == 0x04` là cảnh báo nhiệt và `Thermal.rxCount` tăng khi nhận bản tin môi trường. **Đỏ sáng liên tục** đi kèm `0x08` (lỗi cảm biến) hoặc `0x10` (mất bản tin) cần ghi riêng với hiện tượng **đỏ nháy** do quá nhiệt. Log trước đây kiểm tra ngưỡng trên hai board bằng cách đặt giá trị sát ngưỡng qua debugger. Phép thử vật lý với lọ mẫu **CHƯA CHẠY**. [Logic LED](s32k144/temperature.c) · [Log kiểm tra ngưỡng trước đây](build/s32-temperature/thermal-bus.log)

## Demo đổi ba màu theo từng bản tin

STM32F103C8T6 Blue Pill gửi một byte đếm mỗi giây. S32K144EVB-Q100 nhận byte, đổi màu LED RGB trên board rồi gửi lại nguyên byte. Khi nhận phản hồi, STM32 đảo trạng thái LED PC13 và đổi màu LED RGB ngoài nếu có gắn. Chỉ STM32 phát theo thời gian. Sau xung báo khởi động, mỗi board giữ màu cuối cho đến lần nhận hợp lệ tiếp theo.

| Chiều | ID chuẩn 11 bit | DLC | Payload của bốn lượt đầu | Màu tại đầu nhận |
|---|---|---|---|---|
| STM32 → S32K144 | `0x110` | 1 | `00`, `01`, `02`, `03` | Đỏ, xanh lá, xanh dương, đỏ |
| S32K144 → STM32 | `0x200` | 1 | Cùng byte của lượt vừa nhận | Đỏ, xanh lá, xanh dương, đỏ. PC13 sáng, tắt, sáng, tắt |

Dùng Classic CAN ở normal mode. Phía S32 dùng driver [BMU_CAN_44](../BMU_CAN_44/src/Can_Cfg.c), HRH1/MB1 nhận và HTH5/MB8 gửi. FlexCAN0 dùng clock 8 MHz chia 1 với 16 TQ/bit. Phía STM32 dùng thạch anh HSE 8 MHz trên Blue Pill, SYSCLK 72 MHz, APB1 36 MHz, CAN chia 9 với 8 TQ/bit. Hai phía đều đạt 500 kbit/s, sample point 87,5%. Đây là giao thức demo DLC 1. Hãy nạp đúng **cả hai** ELF trong thư mục này để chạy cặp demo.

## Nối dây khi các board đang tắt nguồn

S32K144EVB-Q100 dùng sẵn transceiver UJA1169 tại J13. Blue Pill cần thêm một module CAN transceiver 3,3 V, ví dụ SN65HVD230. Bảng dùng ký hiệu chân của IC để đối chiếu nếu module ghi nhãn khác. [Sơ đồ S32K144EVB-Q100 Rev C, trang 5](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/S32K/8896/1/SPF-29248_C.pdf#page=5) · [Datasheet SN65HVD230, mục Pin Configuration](https://www.ti.com/lit/ds/symlink/sn65hvd230.pdf)

| Từ | Đến |
|---|---|
| Blue Pill PB9 / CAN1_TX | SN65HVD230 D / TXD, chân IC 1 |
| Blue Pill PB8 / CAN1_RX | SN65HVD230 R / RXD, chân IC 4 |
| Blue Pill 3V3 | SN65HVD230 VCC |
| Blue Pill GND | GND module và một chân GND trên header S32K144EVB |
| SN65HVD230 CANH | J13 chân 1 / CANH trên S32K144EVB |
| SN65HVD230 CANL | J13 chân 2 / CANL trên S32K144EVB |
| RS của SN65HVD230 nếu module đưa ra chân này | GND để chọn high-speed mode |

- Xác định chân 1 theo ký hiệu trên PCB. Dùng một cặp dây xoắn ngắn cho CANH/CANL. Cần một điện trở 120 Ω giữa CANH và CANL tại mỗi đầu. Tính cả điện trở đã có trên module hoặc đã đóng jumper trên EVB. Khi hai board tắt nguồn và đã nối dây, đo giữa CANH và CANL được khoảng **60 Ω**. [Sơ đồ EVB](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/S32K/8896/1/SPF-29248_C.pdf#page=5) · [TI SN65HVD230](https://www.ti.com/lit/ds/symlink/sn65hvd230.pdf)
- Trên EVB-Q100, đặt **J107 ở 1–2** rồi cấp **12 V qua jack J16** cho bài thử dùng transceiver onboard. USB J7 dùng cho OpenSDA. Blue Pill và module lấy nguồn riêng ở phía STM32. Chỉ nối CANH, CANL và GND giữa hai phía. [Hướng dẫn nguồn của NXP](https://www.nxp.com/document/guide/getting-started-with-the-s32k144evb:NGS-S32K144EVB?section=out-of-the-box) · [Hướng dẫn dùng CAN vật lý của NXP](https://community.nxp.com/t5/Model-Based-Design-Toolbox-MBDT/How-to-Build-and-Configure-a-CAN-with-S32K-to-Emulate-Automotive/m-p/754872)
- S32 đã có RGB. Với Blue Pill, có thể dùng ngay PC13 để xem từng phản hồi. Muốn xem ba màu, dùng **RGB cathode chung**. Nối chân chung xuống GND. Nối PA0 → 330 Ω → anode đỏ, PA1 → 330 Ω → anode xanh lá, PA2 → 330 Ω → anode xanh dương. Mỗi màu có điện trở riêng.

## Build và nạp demo RGB một byte

Chạy từ thư mục gốc workspace bằng PowerShell. Script biên dịch lại toàn bộ nguồn demo và dùng startup, linker script của hai project có sẵn. Có thể build riêng bằng đối số `s32k144` hoặc `stm32f103`.

```powershell
python CAN_LED_Demo/build.py
```

| Board | Mã ứng dụng | ELF để nạp Flash |
|---|---|---|
| S32K144 | [s32k144/main.c](s32k144/main.c) | [s32k144.elf](build/s32k144/s32k144.elf) |
| STM32F103C8 | [stm32f103/main.c](stm32f103/main.c) | [stm32f103.elf](build/stm32f103/stm32f103.elf) |

1. **S32 Design Studio 3.4**. Import project ví dụ `S32_Projects/S32K144_Button_RGB` vào một workspace trống. Trong **Run → Debug Configurations**, sao chép cấu hình PEmicro của `S32K144_Button_RGB`, đặt tên `CAN_LED_S32`. Tại **Main → C/C++ Application → Browse…**, chọn đường dẫn đầy đủ đến **s32k144.elf** ở bảng trên. Chọn probe **OpenSDA**, MCU **S32K144F512M15**. Nhấn **Debug** để nạp Flash. Nếu debugger dừng ở `main`, nhấn **F8 / Resume**. Khi FlexCAN báo STARTED, LED chớp trắng khoảng 200 ms rồi tắt để chờ. Một bản tin đến sớm sẽ chuyển ngay sang màu đầu tiên.
2. **STM32CubeIDE**. Cấp nguồn Blue Pill và đặt BOOT0 = 0. Nối ST-LINK SWDIO → PA13, SWCLK → PA14, GND → GND. Nếu probe có chân VTref, nối VTref với 3V3 của target theo nhãn probe. Mở project `STM32_Projects/STM32_LED_CAN`. Trong **Run → Debug Configurations**, sao chép cấu hình ST-LINK của project, chọn **stm32f103.elf** ở **Main → C/C++ Application**. Kiểm tra trong **Startup → Load Image and Symbols** rằng file tải xuống là ELF demo. Nhấn **Debug** rồi **Resume**.
3. **Nếu chỉ cần nạp Blue Pill**, mở STM32CubeProgrammer, chọn **ST-LINK / SWD → Connect**, mở **stm32f103.elf**, chọn **Download** và **Verify**. Reset Blue Pill để bắt đầu gửi. Lượt đầu tiên diễn ra khoảng một giây sau khi STM32 bắt đầu chạy.

## Quan sát và tìm lỗi

| Hiện tượng | Kiểm tra |
|---|---|
| S32 chớp trắng rồi tắt | Controller đã STARTED. Sau khi cả hai board chạy, lần nhận `0x110` đầu tiên làm LED đỏ. |
| S32 tắt mãi, STM32 đã chạy | Trong S32DS xem `S32Led.mode`, `S32Led.rxCount`. Trong CubeIDE xem `StmLed.bootError` (bình thường 0), `StmLed.txQueued`, `StmLed.lastTxByte`. Kiểm tra nguồn J16, CANH/CANL, GND và termination. Nếu `S32Led.busOff` tăng, sửa bus rồi reset S32 để khởi động lại CAN. |
| S32 đổi màu nhưng STM32 chưa báo nhận | Tại S32 xem `S32Led.txConfirmed`, `S32Led.replyDropped`, `S32Led.lastConfirmedHandle`. Tại STM32 xem `StmLed.rxCount`, `StmLed.lastRxId`, `StmLed.lastDlc`, `StmLed.lastRxByte`. Đảm bảo STM32 đã Resume. |
| Muốn xác nhận ID/DLC/byte tại đầu nhận | Đặt breakpoint sau `++S32Led.rxCount` trong `CanIf_RxIndication`, xem `S32Led.lastRxId`, `lastDlc`, `lastByte` trong struct. Phía STM32 dừng sau `++StmLed.rxCount` trong `receiveReplies`. Hai đầu phải ghi lần lượt `0x110/1/NN` và `0x200/1/NN` cho cùng một lượt. Resume cả hai để quan sát nhịp liên tục. |

## Kết quả tại workspace

| Yêu cầu | API/file | Test | Môi trường | Kết quả | Log |
|---|---|---|---|---|---|
| Build hai firmware | [build.py](build.py) | Biên dịch và link hai ELF Flash | S32DS GCC và CubeIDE GCC | ĐẠT | [S32](build/s32k144/build.log), [STM32](build/stm32f103/build.log) |
| Báo sẵn sàng rồi chờ Rx | `CanIf_ControllerModeIndication`, `Board_SetRgb` | Đọc ngõ ra PTD trước và sau 200 ms | S32K144EVB thật, chạy RAM | ĐẠT, trắng rồi tắt | [GDB](build/s32-loopback/board.log) |
| Đổi màu đúng một lần mỗi frame hợp lệ | `CanIf_RxIndication`, `Can_Write` | 6 frame gồm 2 frame giống nhau, 1 sai ID, 1 sai DLC | FlexCAN0 loopback trên S32K144EVB thật | ĐẠT, 4 lần nhận, 4 lần xác nhận Tx. Sáu mẫu GPIO lần lượt đỏ, lá, lá, lá, dương, đỏ | [Kích thích](tests/s32_loopback.c), [kiểm tra](tests/loopback.gdb), [GDB](build/s32-loopback/board.log) |
| LED hai đầu và echo cùng byte | `receiveReplies`, `CanIf_RxIndication` | `0x110 → 0x200` qua hai transceiver | Bus thật S32K144 ↔ STM32 | **CHƯA CHẠY**. Máy nhận OpenSDA và chưa thấy ST-LINK | [OpenSDA](build/s32-loopback/probe.log), [CubeProgrammer](build/stm32f103/probes.log) |

Bài loopback dùng `python CAN_LED_Demo/build.py s32-loopback` và [script GDB](tests/loopback.gdb) với server PEmicro tại cổng 7546. Ảnh test chạy trong SRAM. Để xem kết quả hai board trên bàn, dùng hai ELF Flash trong bảng **Build và nạp**.
