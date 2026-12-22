# UniXNU SM8550 Support

Shared Qualcomm SM8550 (Kalama) platform support for UniXNU: CPU topology, GICv3, UFS, Adreno 740 with NativeMetal, Iris VPU3, NativeIOA2Audio, SM8550 DPU 9.0 and DisplayPort kits, Adreno 740 GPU power/LLCC kits, ADSP/IPC/QRTR/FastRPC/QSH sensor primitives, QTEE/SCM TrustZone helpers, SPMI/PMK8550/TSENS kits, GENI I2C/SMMU/MHI/PCIe0 bus primitives, GMU and SMMU integration, and XNU patches.

`soc.toml` selects `ArmCpu`, `ArmDTPlatform`, `Adreno740`, `NativeMetal`, `QcomIris`, and `NativeIOA2Audio` as the mainline SM8550 stack (`AdrenoMetal` is retained only as an optional deprecated fallback). Device repositories supply memory layout, peripherals, firmware, power policy, and packaging. `kits/Sm8550Platform/` preserves existing filenames and exported symbols for backwards compatibility.

Hardware descriptions use the SM8550 DTS at revision `42f3b40c702abbc37c3a04c95af008cd283aeaf3` of [sm8550-mainline](https://github.com/ianchb/sm8550-mainline).

## Contents

| Path | Contents |
| --- | --- |
| `soc.toml` | SoC profile and mainline component selection (`NativeMetal`, `QcomIris`, `NativeIOA2Audio`). |
| `configs/` | Kernel configuration fragments. |
| `dts/sm8550.dtsi` | Shared SM8550 hardware resources. |
| `patches/xnu/series` | Ordered SoC patches. |
| `kits/Sm8550Platform/` | GMU, command database, GPU/Apps SMMU, GCC, GENI UART, QUP DMA, Video CC operations, and unified host test suite (`test_sm8550_kits.cpp`). |
| `kits/Sm8550Platform/dpu/` | SM8550 DPU 9.0 catalog, SSPP/LM/SmartDMA plane allocator, DSPP color processing, sync helpers, VESA DSC 1.1/1.2 PPS generator (`Sm8550DscPps.h`), read-only DPU observer (`Sm8550DpuObservation`), and DPU host tests. |
| `kits/Sm8550Platform/dp/` | SM8550 QMP v6 Combo PHY DisplayPort register tables (`Sm8550QmpDpTables.h`) and DP Alt-Mode/DPCD/EDID/link-training core (`Sm8550DpCore.h`). |
| `kits/Sm8550Platform/gpu/` | Adreno 740 GMU IFPC power-up builder (`GpuIfpc.h`), SM8550 LLCC v4.1 cache activation (`GpuLlcc.h`), and Adreno 740 OPP/DCVS governor (`GpuDcvsPolicy.h`). |
| `kits/Sm8550Platform/ipc/` | Shared SM8550 MDT, SMEM, SMP2P, GLINK, QMP, RPMh, GPR, AudioReach/APM, QRTR router (`QcomQrtr`), TFTP-over-QRTR (`QcomTftpQrtr.h`), and FastRPC protocol/listener (`QcomFastrpcProto.h`, `QcomFastrpcListener.h`). |
| `kits/Sm8550Platform/sensors/` | Zero-allocation Qualcomm SEE/QSH protobuf codec (`QcomQshPb.h`), QMI `SNS_CLIENT_SVC` ambient light sensor codec (`QcomQshAls.h`), and CoreBrightness HID filter (`QcomAlsHidCore.h`). |
| `kits/Sm8550Platform/trustzone/` | SMCCC/SCM encoders (`QcomScm.h`), QTEE/SHMBridge/RPMB wire helpers (`QcomTeeWire.h`), and QTEE object-invoke transport (`QcomTeeMsg`). |
| `kits/Sm8550Platform/pmic/` | SM8550 SPMI PMIC Arbiter v7 access (`Sm8550SpmiArbiter.h`), PMK8550 RTC/SDAM wall-clock helper (`Sm8550PmkRtc.h`), and PMK8550 ADC5_GEN3 thermistor engine (`Sm8550Adc5Gen3.h`). |
| `kits/Sm8550Platform/thermal/` | SM8550 TSENS v2 controller/sensor map and LMh formatting helpers (`Sm8550Tsens.h`). |
| `kits/Sm8550Platform/bus/` | QUPv3 GENI I2C master engine (`GeniI2c`), firmware-managed Apps SMMU pass-through stream mapper (`SmmuBypass.h`), Apps SMMU RAII lock (`AppsSmmuLock.h`), Qualcomm MHI BHI/BHIe PCIe boot state machine (`MhiBoot`), and SM8550 PCIe0 QMP v5 PHY tables (`WifiPcieTables.h`). |

## Host Unit Tests

Run the DPU 9.0 host unit tests:

```sh
clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I kits/Sm8550Platform/dpu kits/Sm8550Platform/dpu/test_sm8550_dpu9.cpp -o /tmp/test_dpu9 && /tmp/test_dpu9
```

Run the unified SM8550 platform kit host tests (all 9 kits and C modules):

```sh
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -c kits/Sm8550Platform/ipc/QcomQrtr.c -I kits/Sm8550Platform/ipc -o /tmp/QcomQrtr.o && \
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -c kits/Sm8550Platform/dpu/Sm8550DpuObservation.c -I kits/Sm8550Platform/dpu -o /tmp/Sm8550DpuObservation.o && \
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -c kits/Sm8550Platform/trustzone/QcomTeeMsg.c -I kits/Sm8550Platform/trustzone -o /tmp/QcomTeeMsg.o && \
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -c kits/Sm8550Platform/bus/GeniI2c.c -I kits/Sm8550Platform/bus -o /tmp/GeniI2c.o && \
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -c kits/Sm8550Platform/bus/MhiBoot.c -I kits/Sm8550Platform/bus -o /tmp/MhiBoot.o && \
clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I kits/Sm8550Platform kits/Sm8550Platform/test_sm8550_kits.cpp \
  /tmp/QcomQrtr.o /tmp/Sm8550DpuObservation.o /tmp/QcomTeeMsg.o /tmp/GeniI2c.o /tmp/MhiBoot.o \
  -o /tmp/test_kits && /tmp/test_kits
```

## Platform Notes

`Sm8550GeniUart` selects UART14 sources from GPLL0-even, including 51.2 MHz for 3.2 Mbaud. `Sm8550Gcc` serializes shared votes and provides the apps-SMMU configuration lock used by touch, audio, and Bluetooth. `Sm8550QupDma` allocates an unused context bank and ASID, builds 4 KiB tables with `ArmSmmu4K`, and publishes the QUP stream after context readback.
