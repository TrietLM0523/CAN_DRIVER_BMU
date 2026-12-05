# CAN_DRIVER_BMU

Driver CAN của TV1 cho BMU trong dự án FPT BMS. Driver sử dụng FlexCAN0 trên board S32K144EVB để truyền và nhận bản tin Classic CAN ở **500 kbit/s**, với ID chuẩn 11 bit và tối đa 8 byte dữ liệu mỗi bản tin.

**Bạn đã có gì sau khi clone?** Repo này chứa mã nguồn driver, phần tích hợp mẫu cho BMU và các bài test. Để tạo file ELF nạp lên board, bạn cần một project ứng dụng S32DS. Nếu có workspace FPT BMS, dùng **cách A** để chạy firmware gốc. Nếu chỉ có repo này, dùng **cách B** với project đích của bạn.

## Driver và project S32DS khác nhau ở đâu?

| Thành phần | Repo driver `BMU_CAN_44` | Project ứng dụng `S32K144_Button_RGB` |
| --- | --- | --- |
| Điểm bắt đầu | Cung cấp API như `Can_Init()`, `Can_Write()` và các callback. | Startup chạy sau reset rồi chuyển tới `src/main.c`. Ứng dụng quyết định lúc khởi tạo CAN, lúc phát bản tin và cách xử lý dữ liệu nhận. |
| Phần cứng | `Board.c` chọn clock/chân. `Can_FlexCan.c` điều khiển thanh ghi FlexCAN0. | Cung cấp device header `S32K144.h`, startup cho Cortex-M4 và linker script bố trí Flash/RAM. |
| Build | [include/](include/) chứa header, [src/](src/) chứa các file C để project đích biên dịch. | `.project` và `.cproject` cấu hình source folders, include paths, compiler và linker. Cấu hình `Debug_FLASH` tạo ELF để nạp. |
| Kiểm thử | [tests/test_driver.c](tests/test_driver.c) có `main()` riêng cho Unity. | Mỗi bản build chọn một điểm vào: `main()` ứng dụng cho firmware BMU hoặc `main()` của Unity cho firmware test. |

## Cách A — Chạy đúng firmware BMU trên S32K144EVB

Lấy thêm project ứng dụng từ workspace FPT BMS. Nếu clone repo với tên `CAN_DRIVER_BMU`, hãy đặt thư mục clone thành **`BMU_CAN_44`** trong bố cục dưới đây. Project gốc tìm driver bằng đường dẫn tương đối.

```text
FPT_Automotive_Course/
├── BMU_CAN_44/                         ← repo này
└── S32_VER3.4/
    └── Workspace/
        └── S32K144_Button_RGB/         ← project mở trong S32DS
            ├── .project
            ├── .cproject
            ├── include/S32K144.h
            ├── src/main.c
            └── Project_Settings/       ← startup, linker script, cấu hình debug
```

1. Mở **S32 Design Studio 3.4**. Nếu project chưa có trong IDE, chọn **File → Import → General → Existing Projects into Workspace**, trỏ đến `S32K144_Button_RGB` và bỏ chọn **Copy projects into workspace**.
2. Trong **Project Explorer**, mở thư mục liên kết `BMU_Driver`. Bạn sẽ thấy `Can.c`, `Board.c` và các file ở `BMU_CAN_44/src`. Header được tìm qua `${ProjDirPath}/../../../BMU_CAN_44/include`.
3. Chọn **Build Configurations → Set Active → Debug_FLASH**, rồi **Build Project**. Kết quả nằm ở `S32K144_Button_RGB/Debug_FLASH/S32K144_Button_RGB.elf`.
4. Cắm OpenSDA. Trong **Run → Debug Configurations**, chọn `S32K144_Button_RGB_Debug_FLASH_PNE`, nhấn **Debug**, rồi **F8 / Resume** nếu CPU đang dừng ở `main`. Xem `Bmu_Millis` tăng và `Can_State.mode` lên `CAN_CS_STARTED`.

**Một lượt chạy của firmware gốc.** Trong `main.c`, BMU khởi tạo RGB, gọi `Can_Init(&Can_ConfigSets[0])`, kiểm tra controller ở `STOPPED` rồi yêu cầu `STARTED`. SysTick tăng bộ đếm mỗi 1 ms. Vòng lặp chính gọi `Sched_Run()` cho từng tick và yêu cầu gửi một RTR `0x300` lúc khởi động. Scheduler xử lý Read/Write mỗi 5 ms, BusOff/Mode mỗi 10 ms, phát `0x200` mỗi 100 ms và `0x210` mỗi 500 ms. Lịch phát, LED và thời điểm thử restart sau bus-off là hành vi ứng dụng BMU. [Bmu_Sched.c](src/Bmu_Sched.c)

**Build bằng PowerShell trong workspace của nhóm.** Chạy từ `FPT_Automotive_Course`. Script target dùng bản cài tại `S32_VER3.4/eclipse` và `S32_VER3.4/S32DS/build_tools`. Bài test host dùng Python, GCC và `nm` trong PATH, cùng device header của project S32K144. Nếu bố cục bản cài khác, chỉnh đường dẫn trong script tương ứng hoặc build target từ IDE. [build_s32ds.ps1](build_s32ds.ps1) · [verify.py](verify.py)

```powershell
# Chạy Unity trên máy phát triển
python BMU_CAN_44/verify.py host

# Clean build firmware BMU bằng S32DS
powershell -NoProfile -ExecutionPolicy Bypass -File BMU_CAN_44/build_s32ds.ps1
```

## Cách B — Tích hợp driver vào project khác

### 1. Chọn phần mã cần dùng

| Nhóm | File | Việc cần làm trong project đích |
| --- | --- | --- |
| API và trạng thái driver | [Can.h](include/Can.h), [Can.c](src/Can.c) | Dùng các API theo giao diện AUTOSAR Classic 4.4.0 để khởi tạo, chuyển mode, gửi và polling. Các hàm `Can_Ext_*` như loopback và gửi RTR là phần mở rộng của nhóm. [Can_Ext.c](src/Can_Ext.c) |
| Phần cứng | [Board.c](src/Board.c), [Can_FlexCan.c](src/Can_FlexCan.c) | Với S32K144, kiểm tra clock, pin mux, instance và transceiver của board đích. Với ngoại vi khác, ví dụ bxCAN trên STM32F103, cần hiện thực lại các thao tác `Flex_*` và phần khởi tạo board theo tài liệu của MCU đích. |
| Cấu hình mạng | [Can_Cfg.h](include/Can_Cfg.h), [Can_Cfg.c](src/Can_Cfg.c) | Đối chiếu bitrate, CAN ID, DLC, handle và mailbox với ma trận CAN của dự án mới. Cấu hình BMU hiện có một controller, một bộ timing và chín hardware object. |
| Tích hợp tầng trên | [CanIf_Stub.c](src/CanIf_Stub.c), [Det.c](src/Det.c), [SchM_Can.h](include/SchM_Can.h) | CanIf mẫu định tuyến PDU và ghi kết quả vào RAM. DET ghi lỗi. SchM bảo vệ vùng truy cập dùng chung bằng `PRIMASK` trên Cortex-M. Nếu project đã cung cấp các dịch vụ này, chọn một hiện thực cho mỗi hàm và đối chiếu chữ ký, kiểu dữ liệu, cơ chế đồng bộ. |
| Chính sách của BMU | [Bmu_Sched.c](src/Bmu_Sched.c) | Dùng khi cần lịch phát, CRC, LED và phục hồi bus-off của BMU. Với ứng dụng riêng, đưa các hàm polling vào scheduler của ứng dụng và dùng chính sách phát/restart của nó. |

### 2. Nối module vào quá trình build

1. Mở hoặc tạo project cho đúng MCU. Giữ startup, linker script, device header, `main()` và nguồn tick của project đích. Chỉ đưa `tests/` vào cấu hình test.
2. Với S32K144, thêm `BMU_CAN_44/src` vào **source folders** và `BMU_CAN_44/include` vào **compiler include paths** của cấu hình đang build. Để giữ toàn bộ hành vi BMU, biên dịch các file C trong `src/`. Nếu có scheduler và callback riêng, một cấu hình gọn trên cùng board gồm `Can.c`, `Can_Cfg.c`, `Can_FlexCan.c`, `Board.c`, `Det.c` và các callback của ứng dụng. Thêm `Can_Ext.c` nếu dùng API mở rộng. Nếu giữ `Bmu_Sched.c`, hãy cung cấp cả `CanIf_Trace`, `CanIf_Transmit()`, `Can_Ext_GetErrorCounters()` và các hàm RGB mà scheduler gọi.
3. Kiểm tra cấu hình vật lý. Bản gốc dùng **FlexCAN0, PTE4/RX và PTE5/TX ở ALT5**, nguồn oscillator **8 MHz**. Timing gồm prescaler 1, các đoạn Sync/Prop/Phase1/Phase2 bằng 1/7/6/2 TQ, cho 500 kbit/s và điểm lấy mẫu 87,5%. Với nguồn clock mới, tính lại các đoạn timing trong `Can_Cfg.c` và kiểm tra nguồn thực sự được chọn ở `Board.c` và `Flex_Init()`.

### 3. Gọi driver từ ứng dụng

Khởi tạo một lần sau khi board sẵn sàng. Hàm dưới đây trả kết quả về cho `main()` của project đích.

```c
#include "Can.h"

Std_ReturnType AppCan_Start(void)
{
    Can_ControllerStateType mode;
    Can_Init(&Can_ConfigSets[0]);
    if (Can_GetControllerMode(0u, &mode) != E_OK || mode != CAN_CS_STOPPED) {
        return E_NOT_OK;
    }
    return Can_SetControllerMode(0u, CAN_CS_STARTED);
}
```

Đăng ký `Can_MainFunction_Read()` và `Can_MainFunction_Write()` theo chu kỳ 5 ms, `Can_MainFunction_BusOff()` và `Can_MainFunction_Mode()` theo chu kỳ 10 ms để tái hiện lịch BMU. Nếu yêu cầu STARTED chờ xác nhận phần cứng, tiếp tục polling Mode và chỉ phát khi `Can_GetControllerMode()` báo `CAN_CS_STARTED`. Khi dùng `Sched_Run()` của BMU, các lời gọi polling này đã nằm trong scheduler.

**Gửi một frame.** Với PDU dài 8 byte, `CanIf_Transmit(5u, &info)` gọi `Can_Write()` cho HTH 5 (handle truyền), ứng với mailbox 8 và CAN ID `0x200`. `E_OK` nghĩa là driver đã nhận yêu cầu. `CAN_BUSY` nghĩa là HTH còn bận. Khi phần cứng truyền xong, driver trả lại `swPduHandle` qua `CanIf_TxConfirmation()`.

**Nhận một frame.** Frame `0x110` vào mailbox 1. Driver báo HRH 1 (handle nhận) qua `CanIf_RxIndication()`. Stub BMU yêu cầu DLC 8 cho ID này. Nếu ứng dụng cần giữ payload sau khi callback kết thúc, hãy sao chép các byte ngay trong callback. Hai callback còn lại báo bus-off và chuyển mode. [Chữ ký các callback](include/CanIf_Can.h)

Khi đổi ma trận, lưu ý `Can.c` dùng handle làm chỉ mục trong `hwObjects[]`. `CanIf_Stub.c` cũng dùng các chỉ mục này để định tuyến và kiểm tra DLC. Phần mở rộng RTR dùng HTH 8 và chuyển bản trả lời về HRH 3. Hãy cập nhật đồng bộ bảng cấu hình, nơi sử dụng và test liên quan nếu đổi thứ tự handle.

## Kết quả kiểm thử

| Môi trường | Kết quả và bằng chứng |
| --- | --- |
| Máy host | 26/26 ca đạt ở mỗi trong bốn cấu hình VERSION/DET. [Log Unity](build/host.log) |
| S32K144EVB, loopback nội bộ | 17/17 ca đạt trên MCU. [Log loopback](build/loopback-board.log) |
| S32K144EVB, firmware BMU | [Log nạp và kiểm tra firmware](build/bmu-board.log) |
| Bus thật S32K144 ↔ STM32 | **CHƯA CHẠY** theo báo cáo bàn giao TV1. |

[Báo cáo nghiệm thu TV1](NGHIEM_THU_TV1.md) ghi kết quả từng phép thử. Các đường dẫn tới ELF, tài liệu kỹ thuật và project S32DS trong báo cáo sử dụng cấu trúc của workspace FPT BMS đầy đủ.

## Mẫu yêu cầu cho AI khi dùng driver ở dự án khác

Gửi cho AI repo driver **và** project đích. Nếu chỉ chia sẻ được một phần project, ưu tiên file cấu hình build, `main.c`, phần khởi tạo clock/chân, scheduler và bảng CAN ID. Điền thông tin trong ngoặc vuông. Mục nào chưa biết có thể ghi `chưa xác định`.

```text
Tôi muốn tích hợp BMU_CAN_44 vào [tên project và đường dẫn].
MCU/board/revision: [...]. IDE, compiler và cấu hình build: [...].
CAN controller, clock nguồn/tần số, chân RX/TX và transceiver: [...].
Bitrate, sample point, bảng CAN ID/DLC/chiều truyền/chu kỳ: [...].
Scheduler hoặc RTOS hiện có: [...]. Yêu cầu khi bus-off: [...].
Tôi muốn giữ các chức năng BMU sau: [...]. Board và node đối ứng hiện có: [...].

Đọc README, mã driver và cấu hình build của project đích. Lần từ startup/main đến
scheduler và CAN. Chỉ ra file nào dùng lại, file nào phải chỉnh, callback nào
project đích đã có. Kiểm tra pin mux, clock và bộ điều khiển bằng tài liệu đúng
MCU. Với dữ kiện còn thiếu, ghi rõ giả định trước khi cấu hình phần cứng.

Tích hợp trên đường chạy thật của project đích, giữ một main và một nguồn tick.
Build cấu hình đã chọn. Báo file thay đổi, lệnh build, đường dẫn ELF và kết quả
riêng cho host, loopback trên MCU và bus thật. Với bus thật, ghi ID, DLC,
payload và bằng chứng ở đầu nhận. Đánh dấu CHƯA CHẠY cho phép thử còn thiếu.
```
