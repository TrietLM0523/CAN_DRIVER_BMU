# Đọc CAN và AUTOSAR qua firmware FPT BMS

Hai ECU dùng **Classical CAN, khung cơ sở 11 bit, 500 kbit/s, điểm lấy mẫu danh định 87,5%**. Khi nghiệm thu, dùng **AUTOSAR Classic Platform R4.4.0** để xét dịch vụ của driver BMU, dùng **đặc tả nhóm v2.4, C.6.2–C.6.3** để xét các byte trao đổi giữa hai ECU. Định dạng mà firmware và DBC hiện dùng có thể truyền qua CAN, nhưng khác định dạng mà đặc tả nhóm yêu cầu. [Đặc tả v2.4](Bao-cao-dac-ta-BMS-CAN-v2.4.docx) · [DBC hiện tại](../CAN_LED_Demo/BMS_4cell.dbc)

## 1. Tài liệu nào trả lời câu hỏi nào?

| Khi đọc code bạn muốn biết | Nguồn để tra |
|---|---|
| Một frame có những trường gì? Khi nào một ECU được phát? ACK có ý nghĩa gì? | ISO 11898-1 về tầng liên kết và mã hóa vật lý. Bài của CiA có hình minh họa khung cơ sở và giải thích phân xử. [ISO 11898-1](https://www.iso.org/standard/86384.html) · [CAN in Automation – CAN CC](https://www.can-cia.org/can-knowledge/can-cc) |
| Khi nào driver trả `E_OK`, `CAN_BUSY`, gọi callback hay báo bus-off? | AUTOSAR SWS CAN Driver R4.4.0. CanIf nằm trên Can và cung cấp giao diện cho tầng trên. [CAN Driver](AUTOSAR_SWS_CANDriver.pdf) · [CAN Interface](https://www.autosar.org/fileadmin/standards/R18-10_R4.4.0_R1.5.0/CP/AUTOSAR_SWS_CANInterface.pdf) |
| Một khối dữ liệu được bảo vệ đầu-cuối (E2E) bằng CRC, counter và Data ID như thế nào? | AUTOSAR E2E Protocol, mục 6.3 và E2E Library phần `E2E_P01ConfigType`. [Quy tắc Profile 1](https://www.autosar.org/fileadmin/standards/R18-10_R4.4.0_R1.5.0/FO/AUTOSAR_PRS_E2EProtocol.pdf#page=22) · [Cấu hình thư viện](https://www.autosar.org/fileadmin/standards/R18-10_R4.4.0_R1.5.0/CP/AUTOSAR_SWS_E2ELibrary.pdf#page=37) |
| Bản tin nào mang điện áp? Vị trí của cell 2, đơn vị nhiệt độ, chu kỳ phát hay ngưỡng lỗi lấy ở đâu? | C.6 của đặc tả nhóm. DBC mô tả cách giải mã của phiên bản hiện tại. [Đặc tả v2.4](Bao-cao-dac-ta-BMS-CAN-v2.4.docx) · [BMS_4cell.dbc](../CAN_LED_Demo/BMS_4cell.dbc) |
| Ghi thanh ghi nào để phần cứng thực hiện thao tác? | S32K1xx Reference Manual, chương FlexCAN và NXP AN5413 mục 2.9. Phía STM32 dùng RM0008, chương bxCAN. [S32K1xx RM](S32K-RM.pdf) · [AN5413](AN5413.pdf#page=44) · [STM32 RM0008](https://www.st.com/resource/en/reference_manual/rm0008-stm32f101xx-stm32f102xx-stm32f103xx-stm32f105xx-and-stm32f107xx-advanced-armbased-32bit-mcus-stmicroelectronics.pdf) |

**Ba số phiên bản có ý nghĩa riêng.** “CAN 2.0A” là cách gọi thường gặp cho định dạng Classical CAN với ID chuẩn 11 bit đang dùng. “4.4.0” là bản phát hành của đặc tả phần mềm AUTOSAR. “v2.4” là bản đặc tả BMS do nhóm viết. Nếu gọi `Can_GetVersionInfo` trên BMU, phiên bản phần mềm driver do nhóm khai báo là **0.1.0**. [Kiểu khung theo CiA](https://www.can-cia.org/can-knowledge/can-cc) · [Can.h](../BMU_CAN_44/include/Can.h#L11) · [Can_GetVersionInfo](../BMU_CAN_44/src/Can.c#L59)

## 2. Đọc một khung trên bus

| Trường | Ví dụ khi STM32 phát điện áp |
|---|---|
| SOF, ID và phân xử | Phần cứng phát bit bắt đầu và ID `0x110`. CAN phát quảng bá. ID xác định loại bản tin theo thiết kế mạng. Nếu hai node bắt đầu phát data frame chuẩn cùng lúc, ID nhỏ hơn thắng. Ví dụ `0x050` thắng `0x110`. Bản tin ưu tiên cao vẫn phải đợi một frame đang phát dở kết thúc. |
| IDE, RTR, DLC | `IDE=0` chọn ID 11 bit. `RTR=0` chọn data frame. Với `0x110`, `DLC=8` cho biết có tám byte dữ liệu. Remote frame của Classical CAN không mang payload, DLC của nó cho biết độ dài dữ liệu yêu cầu. |
| DATA | Tám byte ứng dụng đã đóng gói. CAN giữ thứ tự byte được giao. Việc ghép hai giá trị 12 bit vào ba byte hoặc đặt CRC ứng dụng ở byte nào thuộc hợp đồng giữa hai ECU. |
| CRC khung, ACK, EOF | Controller tạo và kiểm CRC của khung, xử lý ACK và kết thúc frame. Một node thu hoạt động bình thường có thể ACK một khung hợp lệ ở tầng CAN trước khi phần mềm nhận kiểm CRC ứng dụng. ACK không xác định ECU nào đã cập nhật điện áp. |

Tra định dạng khung cơ sở trong bài của CiA và đối chiếu các trường `StdId`, `IDE`, `RTR`, `DLC` ở ngay nơi firmware tạo header. [CAN CC](https://www.can-cia.org/can-knowledge/can-cc) · [DLC của remote frame](https://software-dl.ti.com/hercules/hercules_docs/latest/hercules/FAQ/FAQ.html) · [Header phát điện áp trên STM32](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L128)

**Hai controller chọn cùng tốc độ bằng hai phép chia khác nhau.** Một bit dài 2 µs ở 500 kbit/s. Điểm lấy mẫu là cuối đoạn trước `PhaseSeg2`. Các giá trị dưới đây tính từ cấu hình mặc định của hai firmware.

| ECU | Cách tính tốc độ | Điểm lấy mẫu và chân đã chọn |
|---|---|---|
| S32K144 FlexCAN0 | Clock 8 MHz, prescaler 1, một bit gồm `1 Sync + 7 Prop + 6 Phase1 + 2 Phase2 = 16 TQ`. Tốc độ `8 MHz / 1 / 16`. Khi ghi `CTRL1`, driver mã hóa mỗi độ dài theo dạng giá trị cấu hình trừ 1. | `14/16 = 87,5%`. PTE4 RX, PTE5 TX, ALT5. [Cấu hình](../BMU_CAN_44/src/Can_Cfg.c#L3) · [Ghi CTRL1](../BMU_CAN_44/src/Can_FlexCan.c#L41) · [Clock và port](../BMU_CAN_44/src/Board.c#L22) |
| STM32F103 bxCAN | HSI 8 MHz chia 2, PLL nhân 9, APB1 chia 1. Clock CAN 36 MHz, prescaler 9, `1 Sync + 6 BS1 + 1 BS2 = 8 TQ`. Tốc độ `36 MHz / 9 / 8`. | `7/8 = 87,5%`. PB8 RX, PB9 TX, CAN1 remap. [Clock](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L351) · [MX_CAN_Init](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L382) · [Pin mux](../STM32_Projects/STM32_LED_CAN/Core/Src/stm32f1xx_hal_msp.c#L102) |

## 3. Đi theo một bản tin thật trong source

**Đúng project để mở.** S32DS dùng `S32_Projects/BMU_S32K144`, cấu hình `Debug_FLASH`. Trong Project Explorer, `BMU_Driver` trỏ tới `BMU_CAN_44/src`, `Application` trỏ tới `CAN_LED_Demo/s32k144`. Cấu hình build loại `Application/main.c` của demo RGB và `Bmu_Sched.c`. Điểm vào của firmware bốn cell là `temperature.c:180`. CubeIDE dùng `STM32_Projects/STM32_LED_CAN` và `Core/Src/main.c`. Cả hai build đọc chung `thermal_can.h` nhờ include path của S32. [Liên kết thư mục](../S32_Projects/BMU_S32K144/.project#L30) · [Include path](../S32_Projects/BMU_S32K144/.cproject#L38) · [Source exclusions](../S32_Projects/BMU_S32K144/.cproject#L136) · [main BMU](../CAN_LED_Demo/s32k144/temperature.c#L180) · [main CMU](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L247)

### STM32 phát điện áp, S32K144 nhận 0x110

1. **Đo.** `CellSample_Update` gọi `CellAdc_Read` khi lấy ADC. Bốn kênh PA0–PA3 đại diện cho bốn cell. Giá trị ứng dụng chuẩn bị phát nằm trong `CellTxMv[0..3]`, đơn vị mV. [Nguồn mẫu](../STM32_Projects/STM32_LED_CAN/Core/Src/cell_adc.c#L11) · [Đọc ADC](../STM32_Projects/STM32_LED_CAN/Core/Src/cell_adc.c#L68)
2. **Đóng gói.** `publishCells` được đặt lịch 100 ms. Với mẫu hợp lệ, `CellCan_Pack` lấy mỗi giá trị trừ 1000 và ghép hai giá trị 12 bit vào ba byte. Firmware đặt counter vào `data[6]`, CRC vào `data[7]`. [Nơi tạo frame](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L103) · [Hàm pack/unpack dùng chung](../STM32_Projects/STM32_LED_CAN/Core/Inc/thermal_can.h#L27)
3. **Phát.** STM32 giao header và dữ liệu cho `HAL_CAN_AddTxMessage`. Bên dưới HAL chọn mailbox, ghi ID vào `TIR`, DLC vào `TDTR`, dữ liệu vào `TDLR/TDHR` rồi đặt bit `TXRQ`. `HAL_OK` ở đây cho biết yêu cầu đã được xếp vào phần cứng. [Lệnh gọi từ ứng dụng](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L139) · [HAL phát của STM32](../STM32_Projects/STM32_LED_CAN/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_can.c#L1222)
4. **Thu.** FlexCAN0 có Rx mailbox MB1 cho `0x110`. Mỗi 5 ms BMU chạy `Can_MainFunction_Read`. Khi `IFLAG1` có cờ, `service` đọc CS, ID, hai word dữ liệu, xóa cờ bằng W1C và đọc `TIMER` để nhả khóa Rx. Nếu MB đang BUSY thì thử lại ở lượt kế tiếp. Với OVERRUN, driver ghi nhận mất dữ liệu qua DET và xử lý mẫu còn trong mailbox. [Bảng MB](../BMU_CAN_44/src/Can_Cfg.c#L18) · [Hàm polling](../BMU_CAN_44/src/Can.c#L224) · [Đọc và mở khóa mailbox](../BMU_CAN_44/src/Can_FlexCan.c#L170)
5. **Giao lên và sử dụng.** `deliver` tạo `Can_HwType` chứa ID, HRH và controller, rồi gọi `CanIf_RxIndication`. Callback ứng dụng kiểm controller, DLC, HRH 1, ID `0x110`. `Protection_Cells` kiểm counter/CRC trước khi xử lý điện áp. Sau khi chấp nhận, xem được `BmuCells.data`, `BmuCells.millivolts` và `BmuCells.rxCount` trên S32. [Giao dữ liệu](../BMU_CAN_44/src/Can_FlexCan.c#L158) · [Callback thật](../CAN_LED_Demo/s32k144/temperature.c#L35) · [Bảo vệ điện áp](../CAN_LED_Demo/s32k144/protection.c#L5)

### S32K144 phát trạng thái, STM32 nhận 0x200

1. `publishStatus` lấy trạng thái pack, cảnh báo, duty, TEC, REC và gọi `CanIf_Transmit(5, &pdu)`. Trong CanIf rút gọn, PDU số 5 ánh xạ tới CAN ID `0x200`. `Can_Write` nhận HTH 5, dùng MB8 và lưu `swPduHandle` để xác nhận đúng yêu cầu. **5** là số nội bộ phần mềm, **8** là số mailbox phần cứng, **0x200** mới xuất hiện trên bus. [Ứng dụng phát](../CAN_LED_Demo/s32k144/temperature.c#L145) · [CanIf ánh xạ](../BMU_CAN_44/src/CanIf_Stub.c#L44) · [Kiểu Can_PduType](../BMU_CAN_44/include/Can_GeneralTypes.h#L25)
2. `Flex_Load` ghi ID và hai word payload vào RAM của MB8, rồi ghi CS cuối cùng để yêu cầu phát. Driver trả `E_OK` khi nhận yêu cầu, hoặc `CAN_BUSY` nếu đối tượng phát đang bận. Sau khi phần cứng báo hoàn tất, `Can_MainFunction_Write` xóa `pending` trước khi gọi `CanIf_TxConfirmation(handle)`. Ứng dụng tăng `Thermal.txConfirmed` cho handle trạng thái. [Nạp mailbox](../BMU_CAN_44/src/Can_FlexCan.c#L139) · [Nhận yêu cầu và xác nhận](../BMU_CAN_44/src/Can.c#L193) · [Callback đếm](../CAN_LED_Demo/s32k144/temperature.c#L81)
3. Ở đầu kia, `pollBmu` trên STM32 lấy frame từ FIFO0, kiểm header và `BmsCan_Accept`, sau đó cập nhật `Peer_Rx200.id`, `.dlc`, `.data`, `.count`. **Muốn biết ứng dụng bên kia thực sự dùng được dữ liệu, xem các biến tại đầu nhận này.** [Bộ lọc](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L267) · [Ứng dụng nhận](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L196) · [HAL đọc FIFO](../STM32_Projects/STM32_LED_CAN/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_can.c#L1480)

## 4. Từ yêu cầu AUTOSAR đến thanh ghi FlexCAN0

Trong kiến trúc AUTOSAR Classic, module `Can` thuộc MCAL (lớp trừu tượng hóa vi điều khiển). Ứng dụng BMU gọi thẳng CanIf rút gọn, phần Can bên dưới dùng backend FlexCAN của nhóm. Để theo một lần phát, đọc từ trái sang phải. Callback hoàn tất đi theo chiều ngược lại. STM32 dùng HAL của ST để thực hiện cùng công việc ở đầu bên kia. [CAN Interface R4.4.0](https://www.autosar.org/fileadmin/standards/R18-10_R4.4.0_R1.5.0/CP/AUTOSAR_SWS_CANInterface.pdf) · [Ứng dụng BMU](../CAN_LED_Demo/s32k144/temperature.c#L145)

```text
S32K144  publishStatus → CanIf_Transmit → Can_Write → Flex_Load → FlexCAN0
                                                                    ↓
                                                  MCP2551 → CANH/CANL → SN65HVD230
                                                                            ↓
STM32    Peer_Rx200 ← BmsCan_Accept ← pollBmu ← HAL_CAN_GetRxMessage ← bxCAN FIFO0
```

Số HRH/HTH dùng trong API là handle của đối tượng nhận/phát. Bảng cấu hình BMU ánh xạ **HRH 0–4 → MB0–4** cho các ID `050, 110, 120, 300, 7E0` và **HTH 5–8 → MB8–11** cho `200, 210, 7E8, 300` (ID viết ở hệ hex). HTH 8 phục vụ yêu cầu remote riêng. [Cấu hình đầy đủ](../BMU_CAN_44/src/Can_Cfg.c#L18)

| Câu hỏi | Yêu cầu tra trong SWS CAN Driver R4.4.0 | Cách project thực hiện |
|---|---|---|
| Mailbox rảnh hoặc bận thì sao? | `SWS_Can_00212`, `SWS_Can_00213`, tr. 67–68 | `Can_Submit` kiểm HTH, ID, DLC, mode, cờ pending và kết quả `Flex_Load`. Nếu bận, yêu cầu cũ được giữ. [Can.c](../BMU_CAN_44/src/Can.c#L193) |
| Làm sao biết PDU nào đã phát? | `SWS_Can_00276`, `SWS_Can_00016`, tr. 42 | Driver lưu `swPduHandle` tới lúc phần cứng hoàn tất, sau đó trả handle qua callback. [Đường xác nhận](../BMU_CAN_44/src/Can.c#L214) |
| Tầng trên nhận thông tin gì? | `SWS_Can_00279`, `SWS_Can_00396`, tr. 45 | Polling giao ID, HRH, controller, chiều dài và con trỏ dữ liệu. Trong `deliver`, mảng byte là biến cục bộ. Callback sao chép dữ liệu cần giữ trước khi trả về. [FlexCAN](../BMU_CAN_44/src/Can_FlexCan.c#L158) · [Ứng dụng](../CAN_LED_Demo/s32k144/temperature.c#L35) |
| Khi bus-off, bên nào quyết định khởi động lại? | `SWS_Can_00020`, tr. 40, chuyển STOPPED trước khi báo CanIf | Driver kiểm `ESR1`, chụp `ECR`, yêu cầu STOPPED, đợi phần cứng xác nhận, xóa Tx chờ và gọi `CanIf_ControllerBusOff`. Ứng dụng BMU ghi nhận FAULT và lập lịch thử restart. [Phát hiện](../BMU_CAN_44/src/Can.c#L118) · [Hoàn tất chuyển mode](../BMU_CAN_44/src/Can.c#L66) · [Ứng dụng xử lý](../CAN_LED_Demo/s32k144/temperature.c#L92) |
| Remote frame thuộc phạm vi nào? | `SWS_Can_00236`, `SWS_Can_00237`, tr. 20, yêu cầu phần cứng bỏ qua RTR đến và module Can không phát dữ liệu do RTR kích hoạt | BMU **chủ động gửi** RTR qua `Can_Ext_SendRemote`. **STM32** dùng HAL, nhận RTR và trả bằng data frame trong ứng dụng. C.6.2 của v2.4 cũng gọi đây là phần mở rộng của mô hình. [API mở rộng](../BMU_CAN_44/src/Can_Ext.c#L21) · [Phản hồi trên STM32](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L224) |

Các mã SWS trên được đối chiếu với Document ID 011, bản 4.4.0. Chúng cho phép truy vết từng hành vi. Chứng minh cả module phù hợp AUTOSAR còn cần kiểm đầy đủ các yêu cầu áp dụng, trường hợp lỗi và cấu hình. [Bản AUTOSAR chính thức](https://www.autosar.org/fileadmin/standards/R18-10_R4.4.0_R1.5.0/CP/AUTOSAR_SWS_CANDriver.pdf)

| Hãy tìm trong source | Vì sao thanh ghi hoặc API đó xuất hiện |
|---|---|
| `Flex_Init`, `Flex_RequestMode`, `Flex_ModeAck` | `MCR` điều khiển reset/freeze và chứa các bit ACK trạng thái. `CTRL1` thiết lập timing, `RXIMR` thiết lập mask cho các MB. Sau `Can_Init` thành công, `Can_State.ready=true` và controller STOPPED. Vòng đợi có giới hạn. C.7.1 ghi `MAXMB=11`, mã hiện tại ghi 31. Đây là chỉ số MB tối đa, còn bảng ứng dụng dùng đến MB11. [Flex_Init](../BMU_CAN_44/src/Can_FlexCan.c#L64) · [Mode ACK](../BMU_CAN_44/src/Can_FlexCan.c#L97) · [Can_Init/DeInit](../BMU_CAN_44/src/Can.c#L39) |
| `RAMn`, `IFLAG1`, `TIMER` | Mỗi MB Classic trong driver gồm bốn word CS, ID, DATA0, DATA1. ID chuẩn nằm ở bit 28..18 của word ID. `IFLAG1` dùng W1C trên chip, ghi 1 vào đúng bit để xóa cờ đó. Nhánh host mô phỏng W1C bằng RAM thông thường. [Ghi cờ trên target](../BMU_CAN_44/src/Can_FlexCan.c#L17) · [Tx MB](../BMU_CAN_44/src/Can_FlexCan.c#L139) · [Rx MB](../BMU_CAN_44/src/Can_FlexCan.c#L170) |
| `Can_GetControllerErrorState`, Rx/Tx error counters | `ESR1.FLTCONF` cho biết error active, error passive hoặc bus-off. `ECR` chứa TEC và REC. Hai API đọc riêng là dịch vụ chuẩn R4.4.0, Rx service ID `0x30` và Tx `0x31`. Bộ đếm CRC/counter sai ở ứng dụng nằm trong `Pack.cells` và `Pack.env`. [CAN Driver, tr. 65–66](AUTOSAR_SWS_CANDriver.pdf#page=65) · [Đọc phần cứng](../BMU_CAN_44/src/Can_FlexCan.c#L126) · [API đọc](../BMU_CAN_44/src/Can.c#L137) |
| `Can_SetBaudrate`, disable/enable interrupt, `Can_CheckWakeup` | Bộ cấu hình hỗ trợ 500 kbit/s khi STOPPED. Driver dùng `irqDepth` để lồng cặp disable/enable. Bản mặc định bật API CheckWakeup nhưng hàm trả `E_NOT_OK`. Code cho phép SLEEP logic trong khi C.7.1 của nhóm yêu cầu từ chối SLEEP. [API](../BMU_CAN_44/src/Can.c#L159) · [Chuyển mode](../BMU_CAN_44/src/Can.c#L95) · [Cấu hình wakeup](../BMU_CAN_44/include/Can_Cfg.h#L11) |
| `Can_Ext_GetErrorCounters`, `Can_Ext_SetLoopback`, `Can_Ext_SendRemote` | Ba tiện ích do nhóm bổ sung. Hàm đầu đọc TEC và REC từ một ảnh chụp ECR. Loopback dùng để thử controller. SendRemote dùng HTH 8. [Can_Ext.c](../BMU_CAN_44/src/Can_Ext.c#L6) |
| `CanIf_Stub.c`, `Det.c`, lịch ứng dụng | CanIf rút gọn ánh xạ PDU phát 5–7 và yêu cầu DLC 8. Macro build `CANIF_APPLICATION_CALLBACKS` chọn callback ứng dụng. DET ghi lỗi. Tick 1 ms, Read/Write được gọi mỗi 5 ms, BusOff/Mode mỗi 10 ms. Req 16 v2.4 yêu cầu polling bus-off mỗi 5 ms. [CanIf](../BMU_CAN_44/src/CanIf_Stub.c#L44) · [Cấu hình build](../S32_Projects/BMU_S32K144/.cproject#L45) · [DET](../BMU_CAN_44/src/Det.c#L12) · [Lịch chạy thật](../CAN_LED_Demo/s32k144/temperature.c#L180) |

## 5. E2E và ma trận bản tin

CRC khung CAN bảo vệ một lần truyền trên bus. CRC E2E là dữ liệu do ứng dụng sinh trước khi gửi và kiểm sau khi nhận. Counter giúp phát hiện lặp hoặc nhảy số. Data ID là giá trị cấu hình được đưa vào phép CRC để ràng buộc dữ liệu với đúng luồng. Nhóm chọn Data ID bằng giá trị số của CAN ID. Hai ECU đều có thể ACK ở tầng CAN, trong khi chỉ ứng dụng dùng đúng cấu hình E2E mới chấp nhận mẫu. [AUTOSAR E2E, mục 6.3](https://www.autosar.org/fileadmin/standards/R18-10_R4.4.0_R1.5.0/FO/AUTOSAR_PRS_E2EProtocol.pdf#page=22)

| Thuộc tính | v2.4, C.6.2–C.6.3 | Firmware đang build |
|---|---|---|
| CRC ứng dụng | Đa thức `0x1D`, khởi tạo hiệu dụng `0x00`, XOR cuối `0x00`. CRC ở byte 0. | Đa thức `0x1D`, khởi tạo `0xFF`, XOR cuối `0xFF`. CRC ở byte 7. |
| Đầu vào CRC trên frame 8 byte | Byte thấp rồi byte cao của Data ID, tiếp theo byte 1–7. | Chỉ byte thấp của CAN ID, tiếp theo byte 0–6. |
| Counter | Nửa thấp byte 1, chạy 0–14. Bộ thu chấp nhận bước +1 hoặc +2. | Cả byte 6 mang giá trị 0–14. Sau khi đồng bộ, chỉ chấp nhận +1. Khi CRC đúng nhưng số nhảy, bỏ mẫu đó và lấy số vừa thấy làm mốc tiếp theo. |
| Dữ liệu cell | Bốn số 12 bit theo thứ tự Intel từ byte 2. | Bốn số 12 bit ghép từ phần cao trước, bắt đầu tại byte 0. |

Đọc đối chiếu vòng lặp CRC và phép kiểm ở `BmsCan_Accept`. Với cùng `0x1D`, thay giá trị đầu, XOR cuối, thứ tự byte hoặc Data ID đều có thể đổi kết quả. [Phép CRC trong firmware](../STM32_Projects/STM32_LED_CAN/Core/Inc/thermal_can.h#L45) · [Bộ thu](../STM32_Projects/STM32_LED_CAN/Core/Inc/thermal_can.h#L65)

**Mức phù hợp với Profile 1.** `PRS_E2E_00070` quy định tham số CRC hiệu dụng. Riêng **biến thể 1A**, `PRS_E2E_00227` chốt vị trí CRC, vị trí counter, chế độ Data ID BOTH và mẫu bit chưa dùng `0xFF`. Vị trí các trường trong Profile 1 tổng quát có thể cấu hình. v2.4 khớp ba thuộc tính đầu của 1A. Cần làm rõ các byte dự trữ bằng 0 ở `0x120` là trường đã định nghĩa với giá trị cố định hay bit chưa dùng trước khi tuyên bố phù hợp 1A. C.6.3 cũng viết dải “byte 1–7” trong khi C.6.2 đặt `0x210` dài 4 byte. Nếu giữ DLC 4, hai đầu cần thống nhất vectơ CRC trên hai byte Data ID và ba byte thực B1–B3. [E2E Profile 1A, tr. 26](https://www.autosar.org/fileadmin/standards/R18-10_R4.4.0_R1.5.0/FO/AUTOSAR_PRS_E2EProtocol.pdf#page=26) · [Cấu hình và dung sai counter](https://www.autosar.org/fileadmin/standards/R18-10_R4.4.0_R1.5.0/CP/AUTOSAR_SWS_E2ELibrary.pdf#page=37) · [Đặc tả nhóm](Bao-cao-dac-ta-BMS-CAN-v2.4.docx)

| ID và chiều | Theo v2.4 | Trong firmware |
|---|---|---|
| `0x050` CMU → BMU, theo sự kiện | DLC 2, mã cảnh báo và counter, bỏ CRC ứng dụng | DLC 8, mã cảnh báo B0, counter B6, CRC B7. [CMU phát](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L103) · [BMU nhận](../CAN_LED_Demo/s32k144/temperature.c#L35) |
| `0x110` CMU → BMU, 100 ms | DLC 8, cờ CMU ở phần cao B1, điện áp ở B2–B7 | Điện áp ở B0–B5, counter B6, CRC B7. [Đóng gói](../STM32_Projects/STM32_LED_CAN/Core/Inc/thermal_can.h#L27) |
| `0x120` CMU → BMU, 500 ms | Nhiệt độ B2–B3, độ ẩm B4–B5 theo Intel, B6–B7 dự trữ 0 | Nhiệt độ B0–B1, độ ẩm B2–B3, byte cao trước. B4 trạng thái cảm biến, B5 đếm lỗi, B6–B7 counter/CRC. [CMU đóng gói](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L84) · [BMU giải mã](../CAN_LED_Demo/s32k144/protection.c#L48) |
| `0x200` BMU → CMU, 100 ms | Trạng thái ở phần cao B1, cờ B2, SOC B3, duty B4, TEC B5, REC B6, cân bằng ở phần thấp B7 | B0 trạng thái, B1 cờ, B2 SOC cố định `0xFF`, B3 duty, B4 TEC, B5 REC, B6–B7 counter/CRC. [BMU đóng gói](../CAN_LED_Demo/s32k144/temperature.c#L145) |
| `0x210` BMU → CMU, 500 ms | DLC 4, CRC, counter, mã lệnh, tham số | DLC 8, B0 mang mặt nạ cân bằng khi contactor mô phỏng đóng. [BMU phát](../CAN_LED_Demo/s32k144/temperature.c#L167) · [CMU nhận](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L224) |
| `0x300` BMU hỏi, CMU trả lời | RTR DLC 4, data DLC 4 mang major/minor/patch/mode | RTR DLC 0, trả data DLC 8 cố định `01 00 00 04 35 00 00 00`. BMU kiểm B3 bằng số cell để đánh dấu đã nhận thông tin. [BMU yêu cầu](../BMU_CAN_44/src/Can_Ext.c#L21) · [CMU trả lời](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L239) · [BMU nhận](../CAN_LED_Demo/s32k144/temperature.c#L66) |
| `0x7E0/0x7E8` CMU hỏi, BMU phản hồi | Cặp frame DLC 8 để kiểm thử | CMU gửi probe, BMU echo, CMU so token và timestamp. v2.4 còn liệt kê `0x001` riêng cho ca tải nền HIL F3. [Probe](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L172) · [Echo](../CAN_LED_Demo/s32k144/temperature.c#L35) |

**Nếu triển khai đúng DLC của v2.4**, cần xét cả codec, CanIf và callback. BMU hiện lọc mọi Rx ứng dụng theo DLC 8, CanIf phát cũng yêu cầu DLC 8. Với RTR, `Can_Ext_SendRemote` truyền con trỏ dữ liệu NULL, còn `Flex_Load` dùng chiều dài PDU làm số byte cần đọc. Để hỗ trợ RTR DLC 4 phải biểu diễn được “yêu cầu 4 byte, payload thực gửi dài 0”. [CanIf phát](../BMU_CAN_44/src/CanIf_Stub.c#L44) · [Bộ lọc Rx ứng dụng](../CAN_LED_Demo/s32k144/temperature.c#L35) · [Can_Ext_SendRemote](../BMU_CAN_44/src/Can_Ext.c#L21) · [Flex_Load](../BMU_CAN_44/src/Can_FlexCan.c#L139)

## 6. Ví dụ tự giải mã và điểm dừng trong IDE

Giả sử cả bốn cell đều **3.700 mV**, counter 0, cờ CMU bằng 0. Mỗi giá trị trên dây là `3700 − 1000 = 2700 = 0xA8C`. Với hai số `0xA8C`, firmware cho ba byte `A8 CA 8C`, còn cách xếp Intel của v2.4 cho `8C CA A8`. ID `0x110` và DLC 8 giống nhau trong cả hai phép.

| Nguồn | B0 | B1 | B2 | B3 | B4 | B5 | B6 | B7 |
|---|---|---|---|---|---|---|---|---|
| Đặc tả v2.4, U17 | **70** | 00 | 8C | CA | A8 | 8C | CA | A8 |
| Hàm C hiện tại | A8 | CA | 8C | A8 | CA | 8C | 00 | **09** |

Để tính `0x70`, đưa chuỗi hex `10 01 00 8C CA A8 8C CA A8` vào CRC của v2.4. Với counter 1, CRC thành `0x2D`. Kiểm tra trên **host** bằng GCC và chính header của firmware cho `accept_fw=1`, `accept_doc=0`. Với CRC hợp lệ theo firmware, chuỗi counter 0 → 2 → 3 cho kết quả **nhận, loại, nhận**. Đây là phép thử codec bằng C trên máy tính. Log hai board của dự án và kết quả đánh giá trước được lưu riêng. [Codec](../STM32_Projects/STM32_LED_CAN/Core/Inc/thermal_can.h#L53) · [Đánh giá v2.4](../acceptance/danh-gia-v2.4.md) · [Log hai board](../acceptance/pc-gui-uart/events.csv)

| Bạn muốn quan sát | Breakpoint hoặc biến trong Expressions |
|---|---|
| Payload ngay trước khi STM32 gửi | `publishCells` tại lời gọi `HAL_CAN_AddTxMessage`. Xem `header.StdId`, `header.DLC`, `data`, `CellTxMv`. [STM32](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L139) |
| Frame đến BMU nhưng có được ứng dụng dùng? | Dừng ở `CanIf_RxIndication`, xem `mb->CanId`, `mb->Hoh`, `pdu->SduLength`. Sau khi hàm xử lý xong, xem `BmuCells.rxCount`, `BmuCells.data`, `BmuCells.millivolts`, `Pack.cells.bad`, `Pack.cells.lastGood`. [BMU Rx](../CAN_LED_Demo/s32k144/temperature.c#L35) |
| BMU nhận yêu cầu phát hay đã phát xong? | `Can_State.tx[5].pending`, `Can_State.tx[5].swPduHandle` và `Thermal.txConfirmed`. Muốn kiểm đầu nhận, xem `Peer_Rx200.count` và `Peer_Rx200.data` trên STM32. [BMU Tx](../BMU_CAN_44/src/Can.c#L214) · [STM32 Rx](../STM32_Projects/STM32_LED_CAN/Core/Src/main.c#L196) |
| Đèn đỏ do lỗi CAN hay quyết định bảo vệ? | **Controller** có `Thermal.mode`, `lastErrorState`, `lastTec`, `lastRec`, `Thermal.busOff`. **Ứng dụng** có `Pack.state`, `Pack.flags`, `Pack.latched`, `Thermal.color`. Xem `updateWarning` để biết nhánh nào chọn màu. Dừng lâu một ECU tại breakpoint có thể làm ECU bên kia báo mất bản tin. [Lịch đọc lỗi](../CAN_LED_Demo/s32k144/temperature.c#L203) · [Quyết định LED](../CAN_LED_Demo/s32k144/temperature.c#L120) |
