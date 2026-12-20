# DroidVM crosvm + GenieZone（GZVM）Windows 镜像配置

本文件说明本仓库为 **DroidVM App（crosvm 后端）跑在 MediaTek GenieZone（`/dev/gzvm`）** 新增的
Windows 11 ARM64 profile。它与原来的 **DroidVM/Gunyah** 配置并存，**不替换、不删除**原有入口。

> 方向说明：这是 **DroidVM App 原生 `.vmpkg`** 路线，产物仍是
> `qcow2`（可 zstd 压缩）+ `vms*.json` + `.vmpkg`，由 App 导入、daemon 启动 crosvm。
> 之前给 **qemu-gzvm / ALS** 的“改 raw、去掉 `.vmpkg`、去掉 SBSA”结论**不适用于本路线**，
> 不要据此删 `.vmpkg` 或把 qcow2 转 raw。ALS 不消费 vmpkg；DroidVM App 消费。

## 1. 快速使用

1. 构建 GZVM 固件（由 firmware 侧负责；crosvm 变体当前产出目录是
   `edk2-aarch64-gzvm/Build/ArmVirtGzvmCrosvm-AArch64/RELEASE_GCC5/FV/`，命名见下）。
2. 在 x64 Windows 上、本仓库根目录执行：

   ```powershell
   powershell -ExecutionPolicy Bypass -File windows_build_gzvm.ps1
   ```

   产出：

   - `win11-droidvm-gzvm.qcow2`（默认不压 qcow2；`COMPRESS=1` 时为 zstd 集群）
   - `win11-droidvm-gzvm.vmpkg`（内嵌 `vms-gzvm.json` + 固件）

3. 把 `.vmpkg` 传到手机，在 DroidVM App 里导入即可。导入后固件位于该 VM 的
   `boot/EDK2-AARCH64-GZVM-CROSVM.fd`，`boot.uefi.firmware` 由导入器自动指向它。

**固件查找/覆盖**（`windows_build_gzvm.ps1`）：

- 默认按顺序找本仓库上一级的：
  1. `..\edk2-aarch64-gzvm\Build\ArmVirtGzvmCrosvm-AArch64\RELEASE_GCC5\FV\EDK2-AARCH64-GZVM-CROSVM.fd`
  2. `..\edk2-aarch64-gzvm\Build\ArmVirtGzvmCrosvm-AArch64\RELEASE_GCC5\FV\edk2-aarch64-gzvm-crosvm.fd`
  3. `..\edk2-aarch64-gzvm\Build\ArmVirtGzvm-AArch64\RELEASE_GCC5\FV\EDK2-AARCH64-GZVM-CROSVM.fd`
  4. `..\edk2-aarch64-gzvm\Build\ArmVirtGzvm-AArch64\RELEASE_GCC5\FV\EDK2-AARCH64-GZVM.fd`
- `$env:GZVM_FIRMWARE = "D:\path\xxx.fd"`（相对路径按本仓库根解析）可显式指定。
- `$env:GZVM_NO_FIRMWARE = "1"` 可跳过固件嵌入（见 §4 回退方式）。
- 固件 teammate 最终确定的名字/路径若不同，只改 `GZVM_FIRMWARE` 或脚本里的候选路径即可；
  `vms-gzvm.json` 的 `boot.uefi.firmware` 是**占位路径**，正常导入不会用到它。
- 找不到固件时脚本会警告并继续（不嵌入）；**此时导入 `.vmpkg` 会走回退逻辑**，见 §4。

入口脚本其它变量（ISO/驱动/SSH/EMS 等）与 `windows_build.ps1` 相同，只把
`VMS_JSON`、输出名、驱动列表和固件换成 GZVM 的。

> 本交付的 GZVM 入口只做 **x64 Windows（路线 A）**。`pack-vmpkg.py` / `macos/build.sh` 虽也支持
> `--firmware` / `VMPKG_FIRMWARE`，但 macOS 路线的安装期 qemu、OOBE 与驱动注入仍按 Gunyah 设计
> （sysprep/OOBE、`rdmapool`/`pvmpower` 等），**未做 GZVM 适配与验证**；若要走 macOS 建 GZVM
> 镜像，需要另行确认那些 Gunyah 假设，不在本次范围。

## 2. `vms-gzvm.json` 字段与依据

DroidVM 配置的默认值来自 App 的 `app/src/main/assets/data/vm-defaults.json` 与
`lib/store/vm/VMConfig.java`；daemon 侧由 `vm/crosvm_command.cpp` 读取并转成 crosvm 参数。
本 profile 的取舍如下（源码版本见 §8）：

| 字段 | 值 | 说明 / 依据 |
|---|---|---|
| `backend` | `crosvm` | DroidVM App 的 crosvm 后端。 |
| `hypervisor` | `geniezone` | **显式写死**。App 的 `AUTO` 解析顺序是 `KVM → GUNYAH → …(qemu) → GENIEZONE`（daemon `vm/command_common.cpp:143-157`）；若设备同时有 `/dev/kvm`，`auto` 会选 KVM 而不是 GZVM。 |
| `protected_vm` | `protected_normal` | App 对 `crosvm + geniezone` 的默认值（`ProtectedVM.defaultFor` 只对 crosvm+gunyah 返回 `pseudo_unprotected`，其余组合返回 `protected_normal`；`protected_without_firmware` 不是 GenieZone 的默认值）。daemon 只在 `PROTECTED_WITHOUT_FIRMWARE` 时加 `--protected-vm-without-firmware`，`protected_normal` 不加 protected 参数；GZVM 首启不要用 Gunyah pVM 的 `protected_without_firmware`。 |
| `pci_msi` | `true` | App 新 VM 默认值（`VMConfig.NEW_VM_DEFAULT_PCI_MSI`）。**依赖 crosvm 侧**：当前 daemon 的 `mbi()` 只在 `hypervisor == GUNYAH` 时传 `--mbi-spis 64`（`vm/crosvm_command.cpp:1223-1239`），GenieZone 不会传。本仓库配套的 crosvm 改动（`/home/zl/xnj/crosvm`）已让 GenieZone 默认启用 MBI/GICv2m（`mbi_spis=64` + FDT `arm,gic-v2m-frame`）；已在真实 `/dev/gzvm` 验证 MADT GIC MSI Frame 0x7000/64/0x40。若使用未打该改动的 crosvm，PCI 设备会退回 INTx。详见 §5。 |
| `swiotlb_mb` | `0` | daemon 对 `PROTECTED_NORMAL` 强制把 swiotlb 归零（`vm/crosvm_command.cpp:1306-1311`）；GZVM 非 protected，不需要 256MB 静态 swiotlb。 |
| `cpu_count` | `1` | GZVM 上 Windows 先用 1 vCPU（GZ PSCI 对多核 Windows 的 `CPU_ON`/context 仍有问题；qemu-gzvm 的 U-AVF 证据）；后续多核另测。 |
| `smt` | `false` | 1 vCPU 时无意义；daemon 会传 `--no-smt`。 |
| `cpu_topology_auto` | `true` | 保持 App 默认；没有 `cpu_affinity`/`cpu_pin_auto` 时不产生额外参数。 |
| `pmu` | `false` | crosvm 的 GenieZone 后端目前报告 `HypervisorCap::ArmPmuV3 = false`，`init_pmu()` 也是 TODO（crosvm `hypervisor/src/geniezone/mod.rs:395-396,571`），所以 PMU 实际不可用；设为 `false` 让 daemon 显式传 `--no-pmu`，不要假装开着。若 Windows 仍因 `MRS PMCCNTR`/PMU 缺失崩溃，那是 crosvm/GZ 的 PMU 模拟或 Windows 侧 workaround，不是本配置项能修。 |
| `hugepages` | `false` | App/daemon 默认是 `true`（daemon 缺省 `--hugepages`）。首启取稳妥值：GenieZone 内存注册/共享与 THP 的组合尚未实测；等 GZVM 内存路径验证后再考虑打开。 |
| `balloon` | `false` | 保持默认关。 |
| `usb` | `false` | 本 profile 不需要 xHCI；`false` 下 App/daemon 不会迁移出 USB 控制器，daemon 传 `--no-usb`。显示输入走 simplefb 的 input bridge + virtio-input，Windows 侧由 `vioinput` 承担，不依赖 USB HID。 |
| `rng` | `false` | 首启不装 `viorng`，减少一个未绑定设备；`--no-rng`。 |
| `peripherals` | `[]` | 无 `VIRTIO_SOUND`、无 `XHCI_USB`。默认 App 模板带 VIRTIO_SOUND，但本 profile 首启不需要音频；`DRIVER_INSTALL` 因此也不装 `viosnd`。要音频时加回 `VIRTIO_SOUND` 并把 `viosnd` 加进 `DRIVER_INSTALL`。 |
| `screens.simplefb` | 开，1280×720，`poll_hz=60`，`input_enabled=true` | Windows 用固件 GOP / simplefb；crosvm 提供 simplefb scanout 与 virtio-input。沿用原 `vms.json` 的配置（App 新 `screens` 排版）。 |
| `screens.gpu-0` | 关 | 不启用 virtio-gpu；无 `viogpudo`/GPU 需求。 |
| `display_blit_provider` | `OFF` | simplefb 是 CPU copy，不走 Adreno Turnip/Vulkan blit（App 文档：`GpuBlitProvider` 对 simplefb 不生效）。显式 OFF 避免在 MediaTek（Mali）上尝试 Turnip；daemon 对 `TURNIP` 也会在非 Adreno 上改读系统 Vulkan，但这里直接关掉更干净。 |
| `display_*`/`gpu_enabled`/`vnc_enabled` | 沿用原模板 | 给旧 App 读的 legacy 字段；与 `screens` 并存，不含 `display_width/height`（否则新 App 会把 simplefb `poll_hz` 折回 30）。 |
| `serial_ports` | COM1 app console + COM2-4 sink + **SBSA num=1 app console, `console: true`** | SBSA PL011（crosvm `hardware=sbsa`，0x6000）设为 guest console，edk2 才会在 FDT/SPCR 指向它；Windows BCD EMS 绑到 ACPI SPCR，提供 SAC>。原 `vms.json` 的 SBSA 配置保持不变。`console: true` 只挂 SBSA；不要改到 COM 上。 |
| `networks` | 1× `br-wifi`（`uplink: wlan0`，schema 2，`net0`） | 供 NetKVM、SSH/RDP、`EMS_SAC_SOURCE=online` 使用。**导入前按手机实际情况改 `name`/`uplink`**，或在 App 导入时按现有网络匹配。 |
| `boot.protocol` | `uefi` | 走固件。 |
| `boot.uefi.firmware` | `/sdcard/Download/EDK2-AARCH64-GZVM-CROSVM.fd`（占位） | 正常打包时固件被嵌进 `.vmpkg`，导入器会把它改写成 `<vm>/boot/EDK2-AARCH64-GZVM-CROSVM.fd`。只有**未嵌入固件**时这个路径才会留在配置里，见 §4。 |
| `boot.uefi.vars_enabled` | `false` | daemon 在 `true` 时追加 `--pflash path=…/edk2-gunyah.vars.fd`（`vm/crosvm_command.cpp:1340-1347`）。edk2-aarch64-gzvm 当前默认 `QEMU_PV_VARS=FALSE`，变量由 `EmuVariableFvbRuntimeDxe` 放内存（`ArmVirtGzvm.dsc:330+`、`ArmVirtQemuFvMain.fdf.inc:54`）；GZVM 首启不依赖 pflash，靠 ESP fallback 的 `\EFI\BOOT\BOOTAA64.EFI` 启动。设为 `false` 避免假定额外 pflash 路径可用。将来要做持久 UEFI 变量/NVRAM 时再验证 pflash/`QEMU_PV_VARS`。 |
| `boot.uefi.vars` | `""` | 用 App 内置 vars（`vars_enabled=false` 时不挂）。 |

**没有带进 GZVM profile 的 Gunyah 字段**：

- `gunyah_dynamic_share`：旧模板残留；当前 App/daemon 已不读取。GZVM 不带。
- `prepare_lend_mthp`：Gunyah 的 memory-lending/THP 语义。GZVM 不带。
  注意 daemon 对**缺失**该键仍按默认 `CHUNKED` 处理并追加
  `--prepare-lend-mthp-mode chunked`（`vm/crosvm_command.cpp:1300-1305`）；crosvm 只在 Gunyah
  hypervisor 内存路径消费该选项（本仓库 crosvm `hypervisor/src/gunyah/mod.rs`），GenieZone 路径
  忽略它。若想完全不发这个 flag，可把它显式设为 `"disabled"`（daemon 不会追加）。

## 3. 驱动：`DRIVER_INSTALL`

`windows_build_gzvm.ps1` 默认：

```
viostor vioinput NetKVM
```

依据：

- `viostor`：virtio-blk 启动盘（`disks[]` 为单颗 qcow2，`bus: virtio`；crosvm 以 virtio-blk-pci 暴露）。**必须**。
- `vioinput`：simplefb 的 input bridge（virtio-keyboard/tablet 等）；**必须**（无 USB HID 路径）。
- `NetKVM`：本 profile 的 NIC；若不要网络可删 NIC 并去掉它。
- 可选 `viosnd`：只有加回 `VIRTIO_SOUND` peripheral 才需要。
- 可选 `vioscsi` / `viofs`：只有新增 virtio-scsi 盘或 virtio-fs 共享目录时才需要；本 profile 没有。
- **不装** `rdmapool` / `pvmpower`：它们是 Gunyah pVM 专用（restricted-DMA pool `ACPI\RDMA0000` 与 root-enumerated `ROOT\PVMPOWER`）。GZVM 首启不需要；fork 驱动的普通 DMA fallback 足够。
  - `windows/build.ps1` 原本只要驱动 zip 里有 `pvmpower-devnode.ps1` 就会 stage 它，unattend 首次开机执行后会创建 `ROOT\PVMPOWER`（即使 `DRIVER_INSTALL` 没装 pvmpower，会留下一个没有驱动的设备）。本分支已改为**只有 `DRIVER_INSTALL` 包含 `pvmpower`（或为空=全部）才 stage**；原 Gunyah 入口默认列表含 `pvmpower`，行为不变。
  - 若你偏要保留 `pvmpower`：它会创建 `ROOT\PVMPOWER`，但在 GZVM 上无对应 hypervisor 支持、属于 inert；同时要把它加进 `DRIVER_INSTALL`，并接受多一个设备。

`DRIVER_INSTALL` 只决定离线注入哪些驱动子目录；`DRIVER_DIR`/`DRIVER_CERT` 与原入口一致。
`testsigning` / `nointegritychecks`、EMS/SAC、SBSA、SSH、RDP 等镜像侧处理全部沿用
`windows/build.ps1`，没有为 GZVM 另写一套镜像逻辑。

## 4. 固件如何进入 `.vmpkg`（`boots[]`）

DroidVM App 的 vmpkg 格式**本来就支持**在 manifest 的 `boots[]` 里携带自定义启动文件：

- App 导出时 `ExportTask::collect_boots()`（daemon `pkg/service.cpp:274-288`）把非内置的
  `boot.uefi.firmware` 记为 `{ archive_path, name, path, kind:"uefi", size }`，并在 tar 数据段里
  写入该文件（daemon `pkg/service.cpp:395-404`）。
- 导入时 `ImportTask::remap_boots()`（daemon `pkg/service.cpp:885-892`）把
  `boot.uefi.firmware` 指向解出的 `boot/` 文件；`package_host_access()`（`pkg/import_preview.cpp:178-190`）
  看到 `boots` 里已有 `kind=uefi` 就把 config 里的 `firmware` 从 host-access 检查里移除。
  App 侧同一逻辑在 `lib/pkg/PackageHostAccess.java`。因此**固件随包走，不需要目标机上的路径，也不会被当成 host access 剥离**。
- `BootFile` 的 JSON 字段见 daemon `pkg/format.cpp:110-134`；`kind` 必须是 `uefi`（小写）。

本仓库的 `pack-vmpkg.ps1` / `pack-vmpkg.py` 增加了**可选**参数（默认不传 = 原行为，`boots: []`）：

```
pack-vmpkg.ps1 ... -Firmware path\EDK2-AARCH64-GZVM-CROSVM.fd
pack-vmpkg.py  ... --firmware path/EDK2-AARCH64-GZVM-CROSVM.fd
```

`windows/build.ps1` 通过环境变量 `VMPKG_FIRMWARE` 使用它；`windows_build_gzvm.ps1` 默认把找到的
GZVM 固件设为 `VMPKG_FIRMWARE`。macOS 路线 `macos/build.sh` 也支持 `VMPKG_FIRMWARE`（可选）。
`pack-vmpkg.ps1`/`.py` 把固件放在 tar 的 disk 之后，并在 manifest 的 `boots[]` 写入 `kind=uefi`；
`boot.uefi.firmware` 的占位值仍保留在 manifest 的 `vm` 里（导入时由 `remap_boots` 覆盖）。

**未嵌入固件时的回退**（`GZVM_NO_FIRMWARE=1` 或找不到 FD）：

- manifest `boots: []`，`boot.uefi.firmware` 保持 `/sdcard/Download/EDK2-AARCH64-GZVM-CROSVM.fd`。
- App 导入时会把该路径列为 host-access：选择 **保留 host access** 并确保 FD 真的在该路径（`adb push`/文件管理器放到 `/sdcard/Download/`），或者导入后在 VM 设置里手动选固件文件。
  选择“剥离 host access”会把 `firmware` 清空，App 会退回内置 `edk2-gunyah.fd`（不是 GZVM 固件）。
- 更旧的 DroidVM 若不支持 `boots[]`，会忽略该数组并保留占位路径——同样需要按上面的方式提供 FD。

嵌入固件依赖当前 DroidVM App/daemon 的 `boots[]` 实现；本仓库不修改 App 格式。

## 5. `pci_msi` 与 GenieZone MBI 的依赖（crosvm 侧已落地）

- App 新 VM 默认 `pci_msi = true`；daemon 把它翻译成 `--mbi-spis 64`，给每个 virtio-pci
  队列一个独立 edge 中断（GICv2m 风格 MSI frame），Windows 通过 EDK2 写进 MADT 的
  GIC MSI Frame 发现它。
- **当前 daemon 的 `mbi()` 只在 `hypervisor == GUNYAH` 时执行**（`vm/crosvm_command.cpp:1223-1239`），
  且注释写着“Only Gunyah has the frame -- the other irq chips refuse it”。因此
  `hypervisor: geniezone` 下 daemon **不会**传 `--mbi-spis`。
- 本线路依赖 crosvm 侧改动让 **GenieZone 默认启用 MBI**（默认 64 个 SPI，并在 FDT 生成
  `arm,gic-v2m-frame` / `mbi-*` 节点），这样 daemon 不传也生效。**该改动已在配套 crosvm
  checkout 实现并在 `/dev/gzvm` 实测通过**；配置保留 `pci_msi: true` 即可。若用未打补丁的
  crosvm，PCI 设备会退回 INTx，设备多时可能不够用。
- `firmware_code_offset` guard：daemon 在 `mbi()` 里用 `vm/host_facts.cpp:273-286` 检查 UEFI
  firmware 的 code offset，小于 `0x20000` 就关 MSI（防旧 edk2-gunyah 被 GIC 设备树覆盖）。
  它只在 `mbi()` 被调用时执行；当前 GenieZone 不调用。crosvm 变体固件已改成
  **ARM64 Image header**（`code0=adr x1,.`、`code1=b 0x20000`、`magic`）且 FV 在 0x20000，
  实测 `firmware_code_offset()` 返回 `0x20000`（>= 阈值），未来即使 daemon 把 `mbi()` 扩到
  GenieZone，也不会被该 guard 关掉 MSI。旧的 3MB qemu 布局 FD 仍返回 `-1`，请使用
  `EDK2-AARCH64-GZVM-CROSVM.fd`。
- 不要求用户改 App 源码；这条依赖在 crosvm/daemon 侧解决。作为临时缓解，本 profile 已经把
  首启设备减到最少（无 USB/RNG/音频，单 NIC，simplefb input）。

## 6. 与 Gunyah 原配置共存

- `vms.json`、`windows_build.ps1`、`macos_build.sh` 的默认入口不变；Gunyah 配置仍保留
  `protected_without_firmware`、`swiotlb_mb=256`、`usb/rng/sound`、`rdmapool`/`pvmpower` 等。
- `pack-vmpkg.*` 不传 `-Firmware`/`--firmware` 时 manifest 仍是 `boots: []`，原有打包行为不变；
  `windows/build.ps1` 不设 `VMPKG_FIRMWARE` 时不嵌入固件；`pvmpower` 在 `DRIVER_INSTALL`
  中的行为不变。
- GZVM 是**新增 profile**：`vms-gzvm.json` + `windows_build_gzvm.ps1` + 本说明。

## 7. 风险与待确认

1. **crosvm GenieZone MBI 已在配套 crosvm 实现并实测**（见 §5）；使用前请确认 crosvm 带该改动，
   否则 `pci_msi: true` 会退回 INTx。DroidVM daemon 自身仍只在 Gunyah 传 `--mbi-spis`，依赖 crosvm 默认。
2. **固件产物名称/布局**：crosvm 变体已构建为
   `Build/ArmVirtGzvmCrosvm-AArch64/RELEASE_GCC5/FV/EDK2-AARCH64-GZVM-CROSVM.fd`
   （FDF `ArmVirtGzvmCrosvm.fdf`；4MB；sha256 `c248d775d890b0787c91f5fd224aa7183b20128b6e8e6267f7f47e86d0e00d47`）。
   入口脚本优先查找新目录，也可用 `GZVM_FIRMWARE` 指定。已验证：
   (a) ARM64 Image header + FV@0x20000（daemon `firmware_code_offset=0x20000`）；
   (b) crosvm GenieZone 以位置参数 KERNEL 加载到 UEFI Shell；
   (c) 固件侧 ACPI（MADT GIC MSI Frame、SPCR、PmReset FADT）、SimpleFb GOP 已实测；Windows 启动仍待镜像验证。
3. **Windows PMU/PMCCNTR**：GenieZone 当前无 PMU（`ArmPmuV3=false`）；U-AVF 证据显示 Windows 可能
   在 `smss` 读 `PMCCNTR` 时崩溃。配置设 `pmu: false` 不解决该问题，需要 crosvm/GZ 的 PMU workaround
   或 Windows 侧处理；首启失败时优先确认这一点。
4. **`vars_enabled=false`**：UEFI 变量在内存，重启后不持久；启动依赖 ESP 的 `\EFI\BOOT\BOOTAA64.EFI`
   （`bcdboot` 已生成）。若后续要持久变量/自定义 BootOrder，需 firmware 侧验证
   `QEMU_PV_VARS`/pflash 后再打开，并配好 `boot.uefi.vars`。
5. **`hugepages=false`**：首启保守值；GZVM 内存注册是否支持 THP/hugepages 未验证。验证后可试打开。
6. **单 vCPU**：多核 GZVM Windows 需要 GZ PSCI context-0 trampoline/GIC affinity 等，不在本次范围。
7. **设备/中断数量**：crosvm 默认 MBI 后 PCI 设备可用 MSI/MSI-X；本 profile 仍保留磁盘、NIC、simplefb input。首启若因中断/设备失败，可先去掉 `networks`/NetKVM 再试。
8. **网络模板**：`br-wifi` / `wlan0` 只是原模板默认；导入时若“existing”模式找不到同名网络，
   会落到“auto”或需要改配置。
9. **pflash**：`vars_enabled=false` 时不挂 pflash；daemon 默认 `edk2-gunyah.vars.fd` 与 GZVM
   `QEMU_VARS.fd` 都是 0xC0000/0x40000 布局，但本 profile 不依赖它。未来开 pflash 要单独验证。
10. **`.vmpkg` 内嵌固件的 App 版本**：需要支持 `boots[]` 的 DroidVM；旧版会忽略 `boots` 并保留
    占位路径（见 §4）。
11. **simplefb / 显示**：Windows 走 firmware GOP + Microsoft Basic Display（无 GPU 驱动）；
    如果 crosvm/FDT 的 simplefb 节点/内存布局不匹配，可能出现分辨率或刷新问题。
12. **未实际构建镜像**：本次只做配置/脚本/文档与静态校验（JSON、`pack-vmpkg.py` 打包回归），
    没有 Windows ISO/宿主机，未在 GZVM 设备上实测。

## 8. 源码引用（App / daemon）

以下路径为 GitHub 仓库内相对路径；本次核对版本：

- DroidVM App：`Droid-VM/DroidVM` @ `3561ea8`
- DroidVM-Daemon：`Droid-VM/DroidVM-Daemon` @ `0446422`

App：

- `app/src/main/java/cn/classfun/droidvm/lib/store/vm/VMConfig.java`（默认值、`migrateBoot`）
- `app/src/main/java/cn/classfun/droidvm/lib/store/vm/ProtectedVM.java`（`defaultFor`/`supportsPseudoUnprotected`）
- `app/src/main/java/cn/classfun/droidvm/lib/store/vm/VMHypervisor.java`（`GENIEZONE` ↔ `/dev/gzvm`、`resolveConfigured`）
- `app/src/main/java/cn/classfun/droidvm/lib/store/vm/BootConfig.java`（`boot.uefi.*` 结构）
- `app/src/main/assets/data/vm-defaults.json`（新 VM 默认配置）
- `app/src/main/java/cn/classfun/droidvm/lib/pkg/PackageHostAccess.java`（vmpkg 导入的 host-access 剥离）
- `app/src/main/java/cn/classfun/droidvm/lib/pkg/PackageManifest.java`、`BootFile.java`
- `app/src/main/java/cn/classfun/droidvm/lib/store/vm/GpuBlitProvider.java`（simplefb 不走 blit）
- `app/src/main/java/cn/classfun/droidvm/ui/vm/pkg/imports/VMPkgImportActivity.java`

Daemon：

- `vm/crosvm_command.cpp`：`hypervisor_args`（:489，GENIEZONE → `--hypervisor geniezone` :519）、
  `mbi()`（:1223-1239）、protected/pmu/rng/smt/usb/hugepages/mthp/swiotlb（:1284-1311）、
  firmware/pflash（:1340-1347）
- `vm/command_common.cpp`：`resolve_hypervisor`（:143-157）
- `vm/host_facts.cpp`：`firmware_code_offset`（:273-286）
- `pkg/service.cpp`：`ExportTask::collect_boots`（:274-288）、`ImportTask::remap_boots`（:885-892）、
  导入 host-access（:718-733）
- `pkg/import_preview.cpp`：`builtin_boot_file` / `package_host_access`（:170-190）
- `pkg/format.cpp`：`BootFile::json` / `parse`（:110-134）
- 测试：`tests/vm_inventory_contract.cpp`（GENIEZONE 保护/swiotlb 断言）

crosvm（本仓库 `crosvm/`）：

- `src/crosvm/sys/linux.rs:2244`：`mbi_spis`
- `aarch64/src/lib.rs:2117+`：`--mbi-spis` 注册 MBI/GICv2m
- `hypervisor/src/geniezone/mod.rs:395-396,571`：GenieZone PMU 未支持、`ArmPmuV3=false`
- `hypervisor/src/gunyah/mod.rs:506,660,765`：`prepare_lend_mthp` 只在 Gunyah 使用

firmware（本仓库 `edk2-aarch64-gzvm/`）：

- `ArmVirtPkg/ArmVirtGzvm.fdf`：FD 布局；`docs/adr/0001-gzvm-architecture.md`
- `ArmVirtPkg/ArmVirtGzvm.dsc:330+`：`EmuVariableFvbRuntimeDxe`；`QEMU_PV_VARS=FALSE`
- `ArmVirtPkg/ArmVirtQemuFvMain.fdf.inc:54`：内存变量驱动

## 26100.4349 八核真机实验配置

`vms-gzvm-26100.json` 单独用于本地的 4 GiB、八核、关闭外部 KD 的
Windows 11 ARM64 测试盘。保留单核模板。启动时把八个 vCPU 限定在
手机的 0–3 号核，配套固件按扁平 MPIDR 发布空闲计数。配套新版 crosvm 根据
模板完整名称和固件指令匹配启用动态绑核，改名后仅保留固定绑核。首次测试禁用网络。

使用启用了 GenieZone 和 Android 显示服务的 DroidVM 设备版 crosvm。
WSL 的 glibc 验证程序不能直接替代 App 内的 Android 可执行文件。
导入前先在空间充足的工作盘上合并快照，父盘路径必须可读，检查镜像后再打包。
禁止直接打包依赖手机绝对路径的写入层。

```bash
qemu-img convert -f qcow2 -O qcow2 local-chain.qcow2 windows-flat.qcow2
qemu-img check windows-flat.qcow2
qemu-img compare local-chain.qcow2 windows-flat.qcow2
python3 pack-vmpkg.py --qcow2 windows-flat.qcow2 --config vms-gzvm-26100.json \
  --firmware win-26100-idle.fd --compression gzip --threads 2 --out windows-8c.vmpkg
```

以上命令假定本机已有可解析完整父链的 local-chain.qcow2。未在已安装的
DroidVM 中验证完整系统盘导入、显示或触控。版本升级后须重新核对固件。
