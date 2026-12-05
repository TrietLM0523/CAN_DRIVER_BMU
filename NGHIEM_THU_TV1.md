# Bàn giao TV1 · BMU S32K144EVB / FlexCAN0

Ngày 30/11/2026. **Đã nạp ứng dụng BMU vào Flash của S32K144EVB qua OpenSDA USB1 (0F784E04).** Clean build S32DS 3.4 đạt. Unity trên host đạt 26/26 ca ở mỗi cấu hình VERSION/DET, Unity loopback trên MCU đạt 17/17 (U01–U16 và configuration). Chưa đo bus thật với STM32. [Host](build/host.log) · [Unity trên kit](build/loopback-board.log) · [Nạp và kiểm tra trên board](build/bmu-board.log)

## Nạp bằng S32 Design Studio 3.4 và xem LED RGB

1. Nối cáp USB dữ liệu từ PC vào cổng **J7 OpenSDA** trên EVB. Mở `S32_VER3.4/s32ds.bat`, chọn workspace `S32_VER3.4/Workspace`. [Hướng dẫn board của NXP](https://www.nxp.com/document/guide/getting-started-with-the-s32k144evb%3ANGS-S32K144EVB)
2. Trong Project Explorer chọn **S32K144_Button_RGB**. Nếu chưa thấy, vào **File → Import → General → Existing Projects into Workspace**, chọn thư mục `S32_VER3.4/Workspace/S32K144_Button_RGB`, bỏ chọn **Copy projects into workspace** để giữ đường dẫn tương đối tới `BMU_CAN_44/src`.
3. Chuột phải project → **Build Configurations → Set Active → Debug_FLASH**, rồi **Build Project**. Kiểm tra Console kết thúc với 0 errors. ELF của ứng dụng nằm ở [Debug_FLASH/S32K144_Button_RGB.elf](../S32_VER3.4/Workspace/S32K144_Button_RGB/Debug_FLASH/S32K144_Button_RGB.elf).
4. Vào **Run → Debug Configurations… → GDB PEMicro Interface Debugging**, chọn **S32K144_Button_RGB_Debug_FLASH_PNE**. Tab **Main** phải trỏ đến ELF ở bước 3. Tab **Debugger** chọn **OpenSDA Embedded Debug – USB Port**, chọn cổng **USB1 – OpenSDA** và target **S32K144F512M15**, giao thức SWD. COM8 là cổng serial phụ. [Cấu hình của project](../S32_VER3.4/Workspace/S32K144_Button_RGB/Project_Settings/Debugger/S32K144_Button_RGB_Debug_FLASH_PNE.launch)
5. Nhấn **Debug** để nạp. Console PEmicro báo **Checksum Verification Successful** khi ghi và kiểm tra Flash xong. Debugger dừng ở đầu `main`; nhấn **Resume (F8)** để CPU bắt đầu chạy ứng dụng. Trong Debug perspective, dùng **Suspend**, thêm `Bmu_BootError`, `Bmu_Millis`, `Can_State.mode` và `CanIf_Trace.txCount` vào **Expressions** khi cần kiểm tra, rồi F8 để tiếp tục.

| LED RGB của ứng dụng | Ý nghĩa sau khi nhấn F8 |
|---|---|
| Xanh dương nháy, 500 ms sáng / 500 ms tắt | FlexCAN0 đã STARTED, scheduler đang chạy, chưa có Rx hợp lệ hoặc Tx được xác nhận trong khoảng 1 giây gần nhất. Có thể xem chỉ với một board. |
| Xanh lá nháy cùng nhịp | Có ít nhất một callback Tx xác nhận hoặc CanIf đã nhận frame qua kiểm tra ID/DLC gần đây. Kiểm tra counter riêng ở mỗi đầu khi nghiệm thu hai chiều. |
| Đỏ sáng liên tục | Init thất bại, hoặc controller đang ngoài STARTED / báo bus-off. Xem `Bmu_BootError`, `Bmu_ErrorState`, `CanIf_Trace.busOffCount`. Khi driver phục hồi, LED trở về nhịp bình thường. |

Trong `main`, Board_InitRgb chạy trước Can_Init để có thể hiển thị lỗi khởi tạo. SysTick và Sched_Run tạo nhịp LED mà không chặn CAN. LED active-low trên PTD15 (đỏ), PTD16 (xanh lá), PTD0 (xanh dương). Đã kiểm chứng trên board qua GPIO: ở 10 ms PDOR=0x00018000, ở 500 ms PDOR=0x00018001. Tại cả hai lần, ready=1, mode=1 và Bmu_BootError=0. Flash đọc lại đủ 10.916 byte khớp image ứng dụng. [Log GPIO và Flash](build/bmu-board.log) · [Log PEmicro](build/bmu-server.log)

## Target và đường chạy

Project `S32_VER3.4/Workspace/S32K144_Button_RGB` có metadata S32DS, device header `S32K144.h`, startup `startup_S32K144.S`, `startup.c`, `system_S32K144.c` và linker `S32K144_64_flash.ld`. Trước khi tích hợp, main tự lập trình FlexCAN để đọc một byte từ ID 0x123 qua PTB0/PTB1. Thư mục `BMU_CAN_44` khi đó chưa được link. Project `flexcan_encrypted_s32k144w` dùng chip khác. File `main.c` ở gốc workspace dùng STM32 HAL.

Project hiện link trực tiếp nguồn `BMU_CAN_44/src` qua linked folder `BMU_Driver`. Reset handler gọi SystemInit và khởi tạo RAM, rồi runtime gọi main. Main khởi tạo driver, yêu cầu STARTED, cấu hình SysTick từ SystemCoreClockUpdate và gửi RTR lúc khởi động. ISR tăng Bmu_Millis. Foreground gọi Sched_Run theo từng tick 1 ms. Read/Write chạy mỗi 5 ms, BusOff/Mode và đọc trạng thái lỗi mỗi 10 ms. BMU phát 0x200 mỗi 100 ms và 0x210 mỗi 500 ms khi có thể nhận yêu cầu. Trường ứng dụng của hai PDU là giá trị khởi động để thử TV1. Bộ lập lịch, CanIf rút gọn và DET đã được bổ sung vì demo cũ chỉ có vòng đọc trực tiếp còn các file stub chính thức trống. [Lệnh gọi trong ELF, symbol và SHA-256](build/target-symbols.log)

## Cấu hình đã đối chiếu

- Căn cứ phạm vi là FPT_BMS §5.5, §6.1, §6.2, §6.7 và §7.4, trang 14–18, 21, 25–26. Workspace không có file Prompt_Codex_CAN_Driver_S32K144.md. DLC và byte của PDU được đối chiếu thêm với tài liệu BMS 2-ECU của nhóm. [Thiết kế FPT BMS](../FPT_BMS.pdf)
- Classic Platform 4.4.0, Document ID 011. Các yêu cầu đã tra gồm SWS_Can_00245 và 00246 cho Init, 00372 và 00373 cho chuyển mode còn chờ, 00212 và 00213 cho nhận lệnh Tx và BUSY, 00020 và 00272–00274 cho bus-off, 00395 cho dữ liệu bị mất, 00515 và 00520 cho REC/TEC. CheckWakeup theo SWS_Can_00485 có switch biên dịch riêng. Bản BMU bật API và trả E_NOT_OK vì không có nguồn wakeup. Bản tắt loại symbol. SLEEP là logical sleep trong chế độ freeze. Ba dịch vụ Can_Ext là API riêng của nhóm. [AUTOSAR CAN Driver R4.4.0](../AUTOSAR_SWS_CANDriver.pdf)
- Thạch anh EVB 8 MHz, SOSC valid, SOSCDIV2 chia 1, CTRL1.CLKSRC chọn oscillator khi MDIS/LPMACK đã xác nhận. Prescaler 1, Sync/Prop/PSEG1/PSEG2 = 1/7/6/2 TQ, RJW 2 TQ. Tốc độ danh định là 8 MHz / 16 = 500 kbit/s, điểm lấy mẫu 14/16 = 87,5%. Các bit timing của CTRL1 bằng 0x00690006, cộng BOFFREC để khóa tự phục hồi. PTE4 RX, PTE5 TX, ALT5 nối tới SBC trên EVB. Chu kỳ bit 2 µs là giá trị tính toán, chờ đo. STM32 dùng APB1 36 MHz, chia 9, 1/6/1 TQ. [AN5413 §2.9](../AN5413.pdf)
- Đối chiếu S32K1XXRM Rev. 12.1 chương 55, cấu trúc mailbox, CODE Rx/Tx, nhận và giải phóng mailbox, disable/freeze và BOFFREC. Trên S32K144, RTR truyền xong làm MB11 thành Rx EMPTY. Polling xử lý cả trường hợp MB11 đã nhận câu trả lời và chuyển dữ liệu lên HRH3. Với Rx, đọc CS, ID và hai word dữ liệu, ghi đúng bit W1C rồi đọc TIMER trước callback. BUSY được thử lại ở tick sau. OVERRUN ghi Det_Runtime và chuyển frame mới nhất hợp lệ. [Reference Manual trong S32DS](../S32_VER3.4/S32DS/help/resources/manuals/k1dev/S32K-RM.pdf)
- Tài liệu errata của NXP phân biệt S32K144 mask 0N47T và 0N57U. Đã đọc bản công khai 0N47T ngày 17/02/2017 và 0N57U ngày 20/04/2020. Với 0N57U, cấu hình chỉ dùng MB, RFEN=0 tránh điều kiện ERR050443. FD/BRS tắt nên ERR011543 không áp dụng cho frame Classic. NXP đã phát hành revision 6 cho 0N57U. Chưa có marking của MCU trên kit để chốt mask và hoàn tất rà soát theo revision tương ứng. [0N47T](https://www.nxp.com/docs/en/errata/S32K144_0N47T.pdf) · [0N57U](https://www.nxp.com/docs/en/errata/S32K144_0N57U.pdf) · [thông báo revision](https://www.nxp.com/pcn/202511019I)

| Handle | Mailbox | CAN ID | Chức năng |
|---|---|---|---|
| HRH0–4 | MB0–4 | 050, 110, 120, 300, 7E0 | Data vào BMU, DLC tối thiểu lần lượt 3/8/8/8/8 |
| HTH5–7 | MB8–10 | 200, 210, 7E8 | Trạng thái, lệnh, trả lời test từ BMU |
| HTH8 | MB11 | 300 | RTR DLC 0, phản hồi data DLC 8 lên HRH3 |

CanIf chọn ID đã cấu hình cho Tx. Can_Write dùng ID trong Can_PduType để có thể chạy U12 và U14 trên cùng một HTH. Can_MainFunction_Write chỉ xác nhận sau IFLAG và CODE hoàn tất, dùng swPduHandle đã giữ cho lần ghi đó. Khi bus-off, driver đợi FRZACK, hủy trạng thái Tx, xóa cờ rồi báo CanIf một lần. Scheduler của tầng trên quyết định restart theo FR7.

## Lệnh đã chạy và sản phẩm

Từ thư mục gốc workspace trong PowerShell:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File BMU_CAN_44/build_s32ds.ps1
python BMU_CAN_44/verify.py all
pnputil /enum-devices /connected /bus USB
```

- [Firmware chính thức, Debug_FLASH của project S32DS](../S32_VER3.4/Workspace/S32K144_Button_RGB/Debug_FLASH/S32K144_Button_RGB.elf). Build target kết thúc với 0 errors, 0 warnings. Các thông báo manifest GHS của installation lúc khởi động có trong log; target dùng GNU ARM 6.3 của S32DS 3.4. [Log S32DS](build/ide-build.log)
- [BMU build lại bằng dòng lệnh](build/bmu/bmu.elf), [firmware Unity loopback](build/loopback/loopback.elf), [firmware peer STM32F103 cho bench TV1](build/peer/stm32-peer.elf). Peer dùng GCC của STM32CubeIDE 2.2.0 và linker script FLASH của project STM32. [Build BMU](build/bmu/build.log) · [Build Unity](build/loopback/build.log) · [Build STM32](build/peer/build.log)
- Unity v2.6.1 được giữ cùng mã nguồn và giấy phép. Host dùng cùng Can.c, Can_FlexCan.c, CanIf, DET và scheduler với target. Riêng clock, ACK phần cứng, hiệu ứng W1C và kích thích gửi/nhận được mô hình hóa. Cấu hình VERSION/DET lần lượt là 0/0, 0/1, 1/0, 1/1. Wakeup API được kiểm tra cả ON/OFF. [Log từng ca](build/host.log)

## Ma trận nghiệm thu

| Yêu cầu | API/file | Test | Môi trường | Kết quả | Log |
|---|---|---|---|---|---|
| Firmware thật gọi driver chính thức | main, Sched_Run, Can_Init | Clean link, nm, objdump | S32DS Debug_FLASH | ĐẠT build/link | [Build](build/ide-build.log), [ELF](build/target-symbols.log) |
| Khi chưa init, con trỏ rỗng, init hai lần | Can_Write, Can_Init, Det | U01–U03 | Host | PASS | [Unity](build/host.log) |
| READY/STOPPED, STARTED và callback, sai mode/controller | Can_Init, Set/GetControllerMode, MainFunction_Mode | U04–U07, lateAck | Host | PASS | [Unity](build/host.log) |
| Sai HTH, null PDU/SDU, DLC 9, HTH bận bảo toàn frame | Can_Write | U08–U11 | Host | PASS | [Unity](build/host.log) |
| Đúng HRH, ID, byte order, PDU handle, lọc ID lạ | Read/Write, CanIf | U12–U14 | Host | PASS | [Unity](build/host.log) |
| Error active, từ chối DeInit khi STARTED | GetControllerErrorState, DeInit | U15–U16 | Host | PASS | [Unity](build/host.log) |
| Timing, bảng MB, SetBaudrate, version, wakeup và logical sleep | Can_Cfg, Can.c, FlexCAN | configuration, kiểm tra symbol bản OFF | Host | PASS | [Unity](build/host.log) |
| Khởi tạo lỗi rồi thử lại, DLC 0, DeInit rồi Init lại | Can_Init/DeInit/Write | initFailureAndRetry, emptyDataAndReinit | Host | PASS | [Unity](build/host.log) |
| Tx đang chờ khi bus-off, cờ Tx cũ, FRZACK trễ, callback chỉ một lần | Can_MainFunction_BusOff/Write/Mode | pendingBusOff, schedulerAndRecovery | Host | PASS | [Unity](build/host.log) |
| Tick 5/10 ms, phát status, thử lại 100/100/100/1000 ms | Bmu_Sched.c | schedulerAndRecovery | Host, thời gian mô phỏng | PASS | [Unity](build/host.log) |
| TEC/REC, đọc đồng thời hai counter, mask ngắt có đếm lồng | API chuẩn, Can_Ext_GetErrorCounters | countersAndIrq | Host | PASS | [Unity](build/host.log) |
| Rx BUSY, W1C giữ cờ khác, overrun, DLC sai, IDE/RTR sai | Flex_Read, CanIf_RxIndication, Det_ReportRuntimeError | rxValidation | Host | PASS | [Unity](build/host.log) |
| RTR 0x300 rồi data 0x300 vào MB3 hoặc MB11 | Can_Ext_SendRemote, Flex_TxDone | remoteResponse | Host | PASS | [Unity](build/host.log) |
| U01–U16 trên silicon, gồm loopback 0x110 | Can_Ext_SetLoopback, test_driver.c | Firmware Unity, Test_Result=0 | S32K144EVB | **17/17 PASS** | [Kết quả đọc từ RAM](build/loopback-board.log) |
| LED theo mode và traffic, ưu tiên lỗi | Board_InitRgb, Board_SetRgb, Sched_Run | rgbHeartbeat, schedulerAndRecovery | Host | PASS | [Unity](build/host.log) |
| Firmware BMU chạy sau khi nạp, ngõ ra heartbeat đổi mức | main, Board_SetRgb | Verify Flash, đọc mode và PDOR ở 10/500 ms | S32K144EVB | PASS cho nhịp xanh dương; xanh lá với peer chưa chạy | [Log](build/bmu-board.log) |
| STM32 → BMU 0x110, BMU → STM32 0x200, RTR/data 0x300 | pollBmu, CanIf, FlexCAN | Ghi ID/DLC/bytes tại từng đầu nhận | Bus thật | **CHƯA CHẠY** | [USB](build/usb.log) |
| Timing vật lý, TEC/REC, dừng và restart theo FR7 | FlexCAN, Bmu_Sched | Đo bit, I11/I12 | Bus thật | **CHƯA CHẠY** | [USB](build/usb.log) |

## Breakpoint và Expressions

Dùng ELF Debug_FLASH trong project S32K144_Button_RGB. Địa chỉ bên dưới lấy từ nm của chính ELF đó. Khi rebuild, lấy lại địa chỉ theo symbol. Dùng biến RAM để theo dõi Rx; đọc trực tiếp CS/TIMER bằng debugger có thể tác động đến khóa mailbox. [Symbol và SHA-256](build/target-symbols.log)

| Điểm dừng | Expressions hoặc Memory | Giá trị cần xem |
|---|---|---|
| Sau Can_Init trong main, hoặc cuối finishMode | `Can_State.ready`, `Can_State.mode`, `Can_State.changing`, `Can_State.target` | READY=true, STOPPED=2 rồi STARTED=1 khi ACK. Can_State ở 0x20000040 |
| Can_MainFunction_Write trước CanIf_TxConfirmation | `Can_State.tx[5].swPduHandle`, `Can_State.tx[5].pending`, `handle`, `CanIf_Trace.lastConfirmed`, `CanIf_Trace.txCount` | HTH5 tương ứng MB8. Xem pending ngay sau khi Can_Submit nhận lệnh; kiểm tra handle trong callback và biến RAM sau khi callback chạy |
| CanIf_RxIndication sau khi tăng rx->count | `CanIf_Trace.rx[1]`, `CanIf_Trace.rx[3]`, `CanIf_Trace.rejected` | HRH1 cho 0x110, HRH3 cho data 0x300. Mỗi record giữ id, dlc, data và count. CanIf_Trace ở 0x2000006C |
| Sched_Run sau khi đọc ECR/ESR1 | `Bmu_Tec`, `Bmu_Rec`, `Bmu_ErrorState`, `Bmu_Millis` | RAM lần lượt 0x20000069, 0x20000068, 0x2000006A, 0x20000104 |
| Can_MainFunction_BusOff và CanIf_ControllerBusOff | `Can_State.busOffTec`, `Can_State.busOffRec`, `Can_State.mode`, `CanIf_Trace.busOffCount` | Snapshot trước freeze, sau đó STOPPED và tăng đúng một lần |
| Det_ReportError / Det_ReportRuntimeError | `Det_Last`, `Det_Runtime` | count/module/api/error. Runtime error cho Rx overrun |
| pollBmu trên STM32 sau khi tăng Peer_Rx200.count | `Peer_Rx200.id`, `Peer_Rx200.dlc`, `Peer_Rx200.data`, `Peer_Rx200.count` | Bằng chứng phía STM32 đã nhận 0x200 |

Các vector sau là **kỳ vọng** để đối chiếu khi có kit. Khởi động peer trước BMU để peer sẵn sàng trả lời RTR khởi động. Với counter đầu tiên bằng 0, STM32 phát 0x110 DLC 8, bytes `80 21 34 56 78 9A 00 06`. Tại BMU lưu record HRH1. Với TEC/REC và các trường status bằng 0, BMU phát 0x200 DLC 8, bytes `00 00 00 00 00 00 00 E9`. Tại STM32 lưu Peer_Rx200. Khi counter đã tăng, so sánh payload cùng lượt phát. Với 0x300, xem rx.StdId/rx.RTR/rx.DLC ngay trong pollBmu trên peer rồi kiểm tra HRH3 phía BMU nhận `01 00 00 04 35 00 00 00`, DLC 8. Lưu snapshot tại đầu nhận và bộ đếm trước/sau. Firmware loopback riêng chạy U01–U16 cùng test configuration, ghi văn bản Unity vào Test_Output và kết quả vào Test_Result (-1 đang chạy, 0 đạt).

## File đã sửa hoặc thêm

| Vị trí | File |
|---|---|
| BMU_CAN_44/include | Board.h, Bmu_Sched.h, Can.h, Can_Cfg.h, Can_Ext.h, Can_FlexCan.h, CanIf_Can.h, Det.h, SchM_Can.h |
| BMU_CAN_44/src | Board.c, Bmu_Sched.c, Can.c, Can_Cfg.c, Can_Ext.c, Can_FlexCan.c, Can_Internal.h, CanIf_Stub.c, Det.c |
| BMU_CAN_44/tests | test_driver.c, register_model.c, unity_config.h, unity/{unity.c, unity.h, unity_internals.h, LICENSE.txt} |
| BMU_CAN_44 | verify.py, build_peer.py, build_s32ds.ps1, NGHIEM_THU_TV1.md, sản phẩm và log trong build/ |
| S32_VER3.4/Workspace/S32K144_Button_RGB | .project, .cproject, src/main.c, Project_Settings/Linker_Files/S32K144_64_flash.ld, Debug_FLASH/ do S32DS sinh lại |
| STM32_Projects/STM32_LED_CAN | Core/Src/main.c, STM32_LED_CAN.ioc. Chọn project này làm peer bench vì có metadata CubeIDE và startup STM32F103C8 |

