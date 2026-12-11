# Driver CAN TV1 trên S32K144 — từ thiết kế đến chỗ gọi trong firmware

**Đối tượng của tài liệu** là driver C trong `BMU_CAN_44` và firmware BMU bốn cell được link bởi project S32DS `BMU_S32K144/Debug_FLASH`. Mã nguồn đối chiếu tại commit `6a3a54fb0c74`. Phần dưới trình bày thiết kế theo quan hệ phụ thuộc trong code. Thứ tự này cũng là cách đọc lại driver khi chuẩn bị báo cáo. Đường tín hiệu ở cả hai board được mô tả trong [Luồng ngoại vi của hệ thống](luong-ngoai-vi-bmu-cmu-va-pc.md).

## 1. Chọn đúng điểm vào

Trong S32DS, thư mục logic **BMU_Driver** liên kết đến `BMU_CAN_44/src`, **Application** đến `CAN_LED_Demo/s32k144`, **Startup_Code** đến startup của project `S32K144_Button_RGB`. Cấu hình biên dịch loại `Application/main.c` của demo RGB và `BMU_Driver/Bmu_Sched.c`. Macro `CANIF_APPLICATION_CALLBACKS` chọn các callback trong `temperature.c`. Bản disassembly lưu trong repo có lệnh nhảy vào `main` và các lệnh gọi bốn hàm polling. [Liên kết thư mục](../S32_Projects/BMU_S32K144/.project#L26) · [Macro build](../S32_Projects/BMU_S32K144/.cproject#L45) · [Danh sách loại khỏi build](../S32_Projects/BMU_S32K144/.cproject#L136) · [Symbol và lệnh gọi trong ELF](../acceptance/BMU_S32K144-symbols.log)

Đường chạy thật bắt đầu ở `temperature.c::main`. BMU khởi tạo RGB và chân nút, cấu hình SysTick 1 ms, gọi `Can_Init(&Can_ConfigSets[0])`, kiểm STOPPED, khởi tạo console rồi yêu cầu STARTED. Vòng lặp chính kiểm thời gian từ `millis`. Mỗi **5 ms** nó xử lý Tx rồi Rx, cập nhật bảo vệ/RGB và xét phát bản tin. Mỗi **10 ms** nó xét bus-off, mode, TEC, REC và phục hồi. Trong bản này SysTick tăng đồng hồ, còn công việc CAN thực hiện trong vòng lặp chính. [SysTick_Handler](../CAN_LED_Demo/s32k144/temperature.c#L33) · [main và lịch chạy](../CAN_LED_Demo/s32k144/temperature.c#L180)

## 2. Năm quyết định thiết kế thể hiện trong mã

| Bài toán cần giải | Quyết định thể hiện trong driver | Kết quả có thể kiểm chứng |
|---|---|---|
| Cần đưa tín hiệu CAN của controller 0 ra board | `Board_CanClockAndPins` kiểm nguồn clock ngoài, bật clock PORT E và FlexCAN0, đặt PTE4 RX và PTE5 TX ở ALT5. Tầng phần cứng dùng `HW = CAN0` trên chip. | Có thể lần một lần ghi từ `HW->CTRL1` đến thanh ghi CAN0. Bản host thay `HW` bằng `Can_TestRegs`. [Board.c](../BMU_CAN_44/src/Board.c#L22) · [Chọn thanh ghi thật hoặc mô hình](../BMU_CAN_44/src/Can_FlexCan.c#L8) |
| Hai ECU phải dùng cùng bit timing | `Can_ConfigSets[0]` chọn clock 8 MHz, chia 1, mỗi bit gồm 1 + 7 + 6 + 2 = 16 TQ, RJW 2 TQ. `Flex_SetTiming` chuyển các số đó thành bitfield của `CTRL1`. | Từ cấu hình tính được 500 kbit/s và điểm lấy mẫu 14/16 = 87,5%. [Bảng timing](../BMU_CAN_44/src/Can_Cfg.c#L3) · [Ghi CTRL1](../BMU_CAN_44/src/Can_FlexCan.c#L41) |
| Tầng trên cần gọi bằng handle, còn chip cần số mailbox | Tách CAN ID, handle phần mềm và số MB trong bảng cấu hình. Kiểu `Can_PduType` mang ID, chiều dài, con trỏ dữ liệu và `swPduHandle` của yêu cầu. | Trong chiều phát trạng thái, handle 5 ánh xạ MB8, CAN ID trên bus là `0x200`. [Kiểu dữ liệu](../BMU_CAN_44/include/Can_GeneralTypes.h#L25) · [Bảng đối tượng](../BMU_CAN_44/src/Can_Cfg.c#L18) |
| Phần mềm cần biết khi nào phần cứng đã sẵn sàng | `Can_State` giữ riêng `ready`, mode đã xác nhận, mode đích và cờ chuyển tiếp. Sau lệnh điều khiển, driver đọc bit ACK rồi mới cập nhật mode. | Có thể quan sát `Can_State.changing` và `Can_State.mode` khi mô hình host trì hoãn ACK. [Trạng thái nội bộ](../BMU_CAN_44/src/Can.c#L9) · [Test lateAck](../BMU_CAN_44/tests/test_driver.c#L215) |
| Một yêu cầu phát có thể bận, hoàn tất muộn hoặc bị hủy lúc bus-off | Mỗi HTH có `pending` và `swPduHandle`. Polling xử lý phần cứng và trả callback cho tầng trên. Bus-off đưa controller về STOPPED, xóa các Tx chờ, sau đó báo ứng dụng. | Có ca thử riêng cho HTH bận, callback một lần và bus-off trùng lúc xuất hiện cờ Tx cũ. [Can_Submit và polling](../BMU_CAN_44/src/Can.c#L193) · [Test pendingBusOff](../BMU_CAN_44/tests/test_driver.c#L174) |

**Cách đọc bảng mailbox của BMU.** HRH là handle nhận, HTH là handle phát. FlexCAN dùng số MB để truy cập RAM của chip. Mỗi mục ở bảng dưới tương ứng một phần tử cấu hình. [Can_HwObjects](../BMU_CAN_44/src/Can_Cfg.c#L18)

| Đối tượng BMU | CAN ID | Công việc trong firmware bốn cell |
|---|---|---|
| HRH 0 / MB0 | `0x050` | Nhận cảnh báo khẩn của CMU |
| HRH 1 / MB1 | `0x110` | Nhận bốn điện áp cell |
| HRH 2 / MB2 | `0x120` | Nhận nhiệt độ, độ ẩm và trạng thái cảm biến |
| HRH 3 / MB3 | `0x300` data | Nhận thông tin CMU, dùng trong tự kiểm |
| HRH 4 / MB4 | `0x7E0` | Nhận yêu cầu echo khi chạy phép thử |
| HTH 5 / MB8 | `0x200` | Phát trạng thái BMU |
| HTH 6 / MB9 | `0x210` | Phát lệnh mang mặt nạ cân bằng |
| HTH 7 / MB10 | `0x7E8` | Phát echo |
| HTH 8 / MB11 | `0x300` RTR | Gửi yêu cầu remote riêng của nhóm. Nếu MB11 đã bắt câu trả lời, backend giao dữ liệu qua HRH 3. |

## 3. Từng API làm gì và ai gọi?

Khai báo public nằm trong `Can.h` và `Can_Ext.h`. Cột cuối ghi rõ hàm được dùng trong **firmware bốn cell** hay trong **bộ thử driver**. Bản mặc định bật DET, VersionInfo và API CheckWakeup. [Can.h](../BMU_CAN_44/include/Can.h#L57) · [Can_Ext.h](../BMU_CAN_44/include/Can_Ext.h) · [Can_Cfg.h](../BMU_CAN_44/include/Can_Cfg.h)

| API | Nhiệm vụ và điều kiện đáng chú ý | Chỗ dùng hoặc ca thử |
|---|---|---|
| [Can_Init](../BMU_CAN_44/src/Can.c#L39) | Nhận bộ cấu hình được hỗ trợ, khởi tạo FlexCAN. Thành công đặt `ready=true`, mode STOPPED. Hàm trả `void`. | [main BMU](../CAN_LED_Demo/s32k144/temperature.c#L180) kiểm lại bằng GetControllerMode. |
| [Can_DeInit](../BMU_CAN_44/src/Can.c#L49) | Kiểm trạng thái, từ chối khi STARTED hoặc đang chuyển mode. Sau khi tắt phần cứng thành công, xóa cấu hình và trạng thái RAM. | [U16_DeinitStarted](../BMU_CAN_44/tests/test_driver.c#L142) và [emptyDataAndReinit](../BMU_CAN_44/tests/test_driver.c#L271) thử vòng đời. |
| [Can_SetControllerMode](../BMU_CAN_44/src/Can.c#L95) | Kiểm chuyển trạng thái, gửi lệnh, chờ ACK tối đa 10.000 lượt trong nhánh chuyển thông thường. Nếu ACK đến muộn, polling tiếp tục kiểm. SLEEP là trạng thái logic dựa trên freeze. | [main](../CAN_LED_Demo/s32k144/temperature.c#L180) yêu cầu STARTED lúc boot và khi đến lịch phục hồi. |
| [Can_GetControllerMode](../BMU_CAN_44/src/Can.c#L131) | Trả mode đã được xác nhận gần nhất qua con trỏ đầu ra. | [main](../CAN_LED_Demo/s32k144/temperature.c#L180) dùng để kiểm STOPPED sau Init. |
| [Can_GetControllerErrorState](../BMU_CAN_44/src/Can.c#L137) | Đọc `ESR1.FLTCONF` qua backend và phân loại error active, passive hoặc bus-off. | [Vòng 10 ms](../CAN_LED_Demo/s32k144/temperature.c#L203) ghi `lastErrorState` cho console. |
| [Can_GetControllerRxErrorCounter](../BMU_CAN_44/src/Can.c#L143) · [Can_GetControllerTxErrorCounter](../BMU_CAN_44/src/Can.c#L149) | Hàm Rx lấy REC từ byte cao của phần thấp ECR, hàm Tx lấy TEC từ byte thấp. Mỗi API đọc thanh ghi một lần. | [main](../CAN_LED_Demo/s32k144/temperature.c#L203) lấy `lastRec` và `lastTec`. [publishStatus](../CAN_LED_Demo/s32k144/temperature.c#L145) chép hai giá trị vào payload. |
| [Can_SetBaudrate](../BMU_CAN_44/src/Can.c#L159) | Chấp nhận ID cấu hình `CAN_BAUDRATE_500K` khi STOPPED và ổn định. Tham số là ID cấu hình, giá trị trong bản này là 0. | [Test configuration](../BMU_CAN_44/tests/test_driver.c#L143) thử ID hợp lệ và sai. Firmware nạp timing ngay trong Init. |
| [Can_GetVersionInfo](../BMU_CAN_44/src/Can.c#L59) | Xuất vendor, module ID và phiên bản phần mềm driver **0.1.0**, khi biên dịch với API này bật. | [Test configuration](../BMU_CAN_44/tests/test_driver.c#L143) đọc phiên bản và thử con trỏ NULL. |
| [Can_DisableControllerInterrupts](../BMU_CAN_44/src/Can.c#L167) · [Can_EnableControllerInterrupts](../BMU_CAN_44/src/Can.c#L175) | Lần disable đầu lưu rồi che các mask. Các lần lồng tăng `irqDepth`. Enable giảm độ sâu, về 0 mới khôi phục mask. | [Test countersAndIrq](../BMU_CAN_44/tests/test_driver.c#L198). Firmware bốn cell chọn polling cho CAN. |
| [Can_CheckWakeup](../BMU_CAN_44/src/Can.c#L183) · [Can_MainFunction_Wakeup](../BMU_CAN_44/include/SchM_Can.h#L5) | API kiểm wakeup mặc định có mặt và trả `E_NOT_OK`. Hàm polling wakeup là macro rỗng vì project chưa cấu hình nguồn đánh thức. | [Test cấu hình](../BMU_CAN_44/tests/test_driver.c#L143). |
| [Can_Write](../BMU_CAN_44/src/Can.c#L213) | Chuyển data PDU vào `Can_Submit`. `E_OK` khi driver nhận yêu cầu, `CAN_BUSY` khi HTH/MB bận, `E_NOT_OK` cho đầu vào hoặc trạng thái không hợp lệ. | [CanIf_Transmit](../BMU_CAN_44/src/CanIf_Stub.c#L44) tạo PDU cho trạng thái, lệnh và echo. |
| [Can_MainFunction_Write](../BMU_CAN_44/src/Can.c#L214) | Duyệt Tx chờ, kiểm `Flex_TxDone`, lấy lại handle, xóa pending rồi gọi TxConfirmation một lần. | [main BMU](../CAN_LED_Demo/s32k144/temperature.c#L203) mỗi 5 ms. [U13](../BMU_CAN_44/tests/test_driver.c#L126) kiểm callback. |
| [Can_MainFunction_Read](../BMU_CAN_44/src/Can.c#L224) | Duyệt HRH khi controller đang chạy, giao MB có dữ liệu cho backend. | [main BMU](../CAN_LED_Demo/s32k144/temperature.c#L203) mỗi 5 ms. |
| [Can_MainFunction_BusOff](../BMU_CAN_44/src/Can.c#L118) | Kiểm cờ bus-off, chụp ECR vào `busOffTec/busOffRec`, yêu cầu STOPPED. | [main BMU](../CAN_LED_Demo/s32k144/temperature.c#L203) mỗi 10 ms. |
| [Can_MainFunction_Mode](../BMU_CAN_44/src/Can.c#L86) | Hoàn tất chuyển mode nếu ACK đến muộn và chuyển thông báo mode còn chờ lên CanIf. | [main BMU](../CAN_LED_Demo/s32k144/temperature.c#L203) mỗi 10 ms, sau kiểm bus-off. |
| [Can_Ext_GetErrorCounters](../BMU_CAN_44/src/Can_Ext.c#L6) | Lấy cả TEC và REC từ cùng một ảnh chụp ECR. | [Test countersAndIrq](../BMU_CAN_44/tests/test_driver.c#L198). Bản BMU đọc qua hai API riêng. |
| [Can_Ext_SetLoopback](../BMU_CAN_44/src/Can_Ext.c#L15) | Khi controller STOPPED ổn định, bật/tắt loopback và điều chỉnh khả năng tự nhận. | [Hàm start của bộ thử](../BMU_CAN_44/tests/test_driver.c#L57) bật loopback trước STARTED. |
| [Can_Ext_SendRemote](../BMU_CAN_44/src/Can_Ext.c#L21) | Yêu cầu RTR ID `0x300`, DLC 0, HTH 8. Tham số là handle dùng cho xác nhận. | [updateWarning](../CAN_LED_Demo/s32k144/temperature.c#L120) xét hỏi lại sau 500 ms khi controller online và còn thiếu thông tin CMU. |

## 4. Từ mỗi nhóm API xuống thanh ghi

| Hàm bên trong | Thao tác làm nên hành vi ở tầng API |
|---|---|
| [Board_CanClockAndPins](../BMU_CAN_44/src/Board.c#L22), [Flex_Init, Flex_Disable, waitMcr](../BMU_CAN_44/src/Can_FlexCan.c#L26) | Bật clock/chân, yêu cầu dừng module, chờ `LPMACK`, vào freeze, reset mềm, kiểm `FRZACK`. Backend cấu hình `MCR`, `CTRL1/2`, xóa RAM, đặt mask nhận riêng cho MB. `waitMcr` có giới hạn 100.000 lượt. |
| [Flex_SetTiming, Flex_ResetObjects](../BMU_CAN_44/src/Can_FlexCan.c#L41) | Mã hóa các đoạn bit vào CTRL1. Với mỗi đối tượng, ghi ID chuẩn dịch trái 18, đặt MB nhận thành RX_EMPTY hoặc MB phát thành TX_INACTIVE. `MAXMB=31`, bảng ứng dụng dùng tới MB11. |
| [Flex_RequestMode, Flex_ModeAck](../BMU_CAN_44/src/Can_FlexCan.c#L87), [finishMode](../BMU_CAN_44/src/Can.c#L66) | Điều khiển HALT/freeze, đọc ACK từ MCR. Khi STOPPED, khởi tạo lại MB và xóa Tx chờ. Nhánh bus-off gọi callback sau bước này. |
| [Can_Submit](../BMU_CAN_44/src/Can.c#L193), [Flex_Load](../BMU_CAN_44/src/Can_FlexCan.c#L139) | Kiểm HTH, loại frame, ID 11 bit, chiều dài tối đa 8, mode và trạng thái MB. Sao chép byte dữ liệu vào hai word, xóa cờ MB cũ, ghi ID và dữ liệu trước. Ghi CS với CODE TX_ONCE ở bước cuối để bắt đầu phát. Nhận thành công mới lưu handle và đánh dấu pending. |
| [Flex_Read, Flex_TxDone, service](../BMU_CAN_44/src/Can_FlexCan.c#L170), [deliver](../BMU_CAN_44/src/Can_FlexCan.c#L158) | Kiểm IFLAG1 và CS. Với Rx đầy, đọc ID và hai word, xóa đúng cờ bằng W1C rồi đọc TIMER để mở khóa. Nếu BUSY thì để cờ cho lượt sau. OVERRUN báo `CAN_E_DATALOST`. `deliver` kiểm IDE/RTR/ID/DLC, dựng lại mảng byte và gọi CanIf ngay khi mảng cục bộ còn hiệu lực. |
| [Flex_ErrorState, Flex_BusOff, Flex_ClearBusOff, Flex_Counters](../BMU_CAN_44/src/Can_FlexCan.c#L126) | Đọc phân loại lỗi và BOFFINT từ ESR1, xóa cờ bus-off bằng W1C, đọc bộ đếm từ ECR. Trên chip `clearFlags` ghi mask vào thanh ghi. Nhánh host mô phỏng hiệu ứng xóa bit bằng RAM. [Hai cách triển khai W1C](../BMU_CAN_44/src/Can_FlexCan.c#L8) |
| [Flex_Loopback, Flex_MaskInterrupts, Flex_RestoreInterrupts](../BMU_CAN_44/src/Can_FlexCan.c#L104), [Can_EnterExclusive, Can_ExitExclusive](../BMU_CAN_44/include/SchM_Can.h#L10) | Backend đổi LPB/SRXDIS hoặc lưu/khôi phục mask của controller. Cặp hàm SchM lưu/khôi phục PRIMASK trên Cortex-M để bảo vệ thao tác kiểm và cập nhật trạng thái dùng chung. |
| [error, valid, output](../BMU_CAN_44/src/Can.c#L18), [running](../BMU_CAN_44/src/Can.c#L189), [Can_CanConfigure](../BMU_CAN_44/src/Can.c#L155) | Kiểm khởi tạo, controller 0, con trỏ, điều kiện chạy/cấu hình. Khi bật DET, lỗi sử dụng API đi vào `Det_Last`. Lỗi runtime như mất dữ liệu do overrun đi vào `Det_Runtime`. [Det_ReportError và Det_ReportRuntimeError](../BMU_CAN_44/src/Det.c#L3) |

## 5. Đọc ba tình huống theo đúng chiều gọi

**Phát trạng thái `0x200`.** `publishStatus` dựng tám byte → `CanIf_Transmit(5, &pdu)` → `Can_Write` → `Can_Submit` → `Flex_Load(MB8)`. Khi phần cứng báo hoàn tất, `Can_MainFunction_Write` gọi `CanIf_TxConfirmation(5)` và ứng dụng tăng `Thermal.txConfirmed`. Trên STM32, `Peer_Rx200.count` tăng sau khi kiểm header và dữ liệu ứng dụng. Ba điểm quan sát tương ứng với lúc nhận yêu cầu, hoàn tất phát và ứng dụng đầu kia chấp nhận. [Ứng dụng BMU phát](../CAN_LED_Demo/s32k144/temperature.c#L145) · [CanIf rút gọn](../BMU_CAN_44/src/CanIf_Stub.c#L44) · [Callback BMU](../CAN_LED_Demo/s32k144/temperature.c#L81) · [STM32 nhận](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L196)

**Nhận điện áp `0x110`.** Từ MB1, `deliver` giao `Can_HwType` có controller 0, HRH 1, ID `0x110`, cùng số byte và con trỏ payload. `CanIf_RxIndication` trong ứng dụng yêu cầu DLC 8 và gọi `Protection_Cells`. Khi dữ liệu hợp lệ, ứng dụng sao chép tám byte vào `BmuCells.data`, cập nhật `BmuCells.millivolts` và tăng `BmuCells.rxCount`. CRC/counter ứng dụng được kiểm trong `BmsCan_Accept`. [Callback nhận thật](../CAN_LED_Demo/s32k144/temperature.c#L35) · [Bảo vệ cell](../CAN_LED_Demo/s32k144/protection.c#L5) · [Bộ kiểm chung](../STM32_Projects/STM32_LED_CAN/Core/Inc/thermal_can.h#L65)

**Bus-off trong lúc còn Tx.** `Can_MainFunction_BusOff` chụp TEC/REC và yêu cầu STOPPED. Sau ACK, `finishMode` xóa Tx cũ rồi gọi `CanIf_ControllerBusOff`. Callback chốt `WARN_CAN`, mở contactor mô phỏng, tăng `Thermal.busOff` và đặt lịch restart. Vòng 10 ms của **ứng dụng** gọi lại STARTED sau các khoảng thử ban đầu 100 ms, sau đó 1 s. Callback mode thông thường cập nhật `Thermal.mode`. Trong test host `pendingBusOff`, kết quả yêu cầu đúng một callback bus-off và không phát sinh TxConfirmation cho yêu cầu bị hủy. [Driver](../BMU_CAN_44/src/Can.c#L66) · [Callback ứng dụng](../CAN_LED_Demo/s32k144/temperature.c#L86) · [Điều kiện restart](../CAN_LED_Demo/s32k144/temperature.c#L203) · [Ca thử host](../BMU_CAN_44/tests/test_driver.c#L174)

## 6. Bằng chứng dùng cho báo cáo và slide

| Điều có thể trình bày | Môi trường và nguồn để kiểm lại |
|---|---|
| Driver qua 26/26 ca trong từng tổ hợp VersionInfo/Wakeup bật hoặc tắt và DET bật hoặc tắt. Gồm bốn lần chạy cùng bộ ca. | **Host, GCC + Unity**, mô hình thanh ghi. Có thử ACK muộn, bus-off với Tx chờ, TEC/REC, đọc Rx, gọi lặp và DeInit/Init. [Kịch bản build host](../BMU_CAN_44/verify.py#L67) · [Ca thử](../BMU_CAN_44/tests/test_driver.c#L174) · [Log host](../BMU_CAN_44/build/host.log) |
| 17/17 ca qua trên S32K144 ở loopback nội bộ. | **Một board**, gồm U01–U16 của bộ thử driver và ca configuration. [Kết quả Unity trên chip](../BMU_CAN_44/build/loopback-board.log) |
| S32 nhận được `0x110`, HRH 1, DLC 8 và bốn điện áp. STM32 cũng có bản ghi nhận `0x200`, DLC 8. | **Hai board**, dùng các lần đọc RAM tại đầu nhận. Có log riêng cho từng giai đoạn. [Điện áp nhận tại BMU](../CAN_LED_Demo/build/s32-temperature/cell-voltage-bus.log) · [Trạng thái nhận tại CMU](../CAN_LED_Demo/build/s32-temperature/battery-protection.log) |
| Firmware BMU của project IDE link được với driver thật. | **Build S32DS**, có log 0 lỗi/0 cảnh báo và bảng symbol. Bản BMU đã nạp, đọc lại 36.744 byte trong 7 section là `firmware_verified/s32-temperature.elf` với SHA-256 bắt đầu `6a22beb1`. Việc chạy trên board với chính ELF managed build `BMU_S32K144.elf` **CHƯA CHẠY** theo hồ sơ hiện có. [Build IDE](../acceptance/BMU_S32K144-build.log) · [Symbol](../acceptance/BMU_S32K144-symbols.log) · [Log nạp và kiểm tra](../CAN_LED_Demo/build/s32-temperature/flash-and-startup.log) · [ELF đã nạp](../firmware_verified/s32-temperature.elf) |

**Gợi ý cho ba slide driver.** Slide thiết kế dùng bảng năm quyết định và bảng MB. Slide luồng chạy dùng ví dụ `0x200` với ba đại lượng 5, MB8, `0x200` và hai biến ở hai đầu. Slide kiểm chứng ghi rõ host, loopback, hai board cạnh từng con số. Mô tả phạm vi là **driver FlexCAN0 tự viết với API tham chiếu AUTOSAR và CanIf rút gọn**. Phép thử bus-off với Tx chờ trong bảng là kết quả host. [CanIf đang dùng](../BMU_CAN_44/src/CanIf_Stub.c#L44) · [Bộ thử bus-off](../BMU_CAN_44/tests/test_driver.c#L174)
