# xnj 手机本地 Windows 11 ARM64

多核和手机原生界面请先阅读 [Android 控制台](ANDROID.md)。下文记录原单核 X11 路径。
## 使用

1. 在手机上打开 Termux:X11，进入现有 Debian 桌面。在应用菜单的系统分类选择 **xnj Windows 11 ARM64**。也可用 Debian 用户 zl 执行 `DISPLAY=:1 /home/zl/xnj-lab/xnj-win`。当前配置依赖此手机可用的 /dev/gzvm 和 X11 会话。无需连接电脑。
2. 等待 Windows 完成引导。若出现“系统准备工具”，选**取消**，保留当前审核模式。确认会触发系统部署流程。建议横屏，触摸由 Termux:X11 转为鼠标操作。验证过窗口键盘与鼠标事件，未实测手指或多点触控。
3. 再次打开菜单项可回到运行中的虚拟机。窗口关闭时虚拟机会继续运行。退出请用 Windows 开始菜单 → 电源 → 关机。选择重新启动后，若窗口退出，再点一次启动器。
4. 不要在虚拟机运行中结束 Debian、清空目录或挂载磁盘。新启动要求可用空间大于 3,000,000 KiB。运行中低于 1.8 GB 会强制终止，可能丢失未写入的数据。建议在下载或安装软件前先腾空间。

## 本次验证

- 在真机 GenieZone 上用 1 个虚拟 CPU、4096 MiB 内存和 1280×720 显示启动。VirtIO 键盘和绝对定位鼠标均安装成功，安装日志返回 0。验证了开始菜单、资源管理器和正常关机。
- 快速启动曾导致审核模式无法恢复桌面。只在测试盘把 HiberbootEnabled 设为 0，保留修改前的副本。之后从手机本地磁盘冷启动，成功回到中文桌面，再次点击任务栏打开资源管理器。通过应用菜单入口重复启动时，进程号保持不变。
- 仍为 Windows 审核及测试模式。手机端 local.py 在内核调试通道中处理特定版本 26100.4349 的计时器及 PMU 兼容问题。更换内核或停用调试可能影响启动。尚未在 GenieZone 底层实现等效修复。原单核配置未设置网络、音频或正确的系统时间。多核实验固件已另行适配 PL030。当前 crosvm 关闭了沙箱，仅供隔离测试，避免使用个人账号或敏感数据。

## 文件与恢复

手机目录为 `/home/zl/xnj-lab`。依赖顺序从可写盘到底盘如下。

```text
desktop.qcow2 → installed.qcow2 → checkpoint.qcow2 → windows.qcow2
```

每次启动的 run.*/active.qcow2 是可写层的硬链接，不能作为独立快照。查看本次日志可在 Debian 中执行以下命令。

```sh
cd "$(cat /home/zl/xnj-lab/latest)"
tail -n 10 kd.log vm.log viewer.log
```

电脑上的 WSL Ubuntu-24.04 使用 ZL 用户。工具目录为 ~/xnj-build/phone-console，磁盘目录为 ~/xnj-build/os。留存的冷启动基线与手机运行后新增的数据相互独立。WSL 磁盘依赖顺序如下。

```text
cold-stable.qcow2 → installed.qcow2 → specialize.qcow2 → test.qcow2
```

xnj-interactive-layers.tar.zst 只含前两层和 interactive.sha256，必须保留后两层。手机和 WSL 路径不同。不要直接互换两端的增量盘。检查 WSL 基线并创建独立测试盘可执行以下命令。

```sh
cd ~/xnj-build/os
sha256sum -c interactive.sha256 &&
qemu-img info --backing-chain cold-stable.qcow2 &&
test ! -e trial-local.qcow2 &&
qemu-img create -f qcow2 -F qcow2 -b "$PWD/cold-stable.qcow2" trial-local.qcow2
```

## 构建手机控制台

仅适用于已配置串口调试和 VirtIO 驱动的指定测试镜像。请自行准备 ARM64 crosvm（GenieZone、simplefb、qcow、输入设备）并命名为 watch，使用对应 GZVM EDK2 固件 uart.fd。操作系统、驱动、第三方汇编和构建产物均未随源码分发。上述 WSL 路径为开发机示例。

在开发机上安装 binutils-aarch64-linux-gnu，准备 [U-AVF 源码](https://github.com/dt0-imsyu/U-AVF/tree/2b8a8619c8e2d8e815d7f121fac993c2ba937198)，按其许可使用。执行 `./build-pmu.sh /path/to/U-AVF`，将生成的 pmu.bin 和控制台文件放到手机 Debian 的 /home/zl/xnj-lab，与上述镜像链放在一起。不要覆盖运行中的文件。

在手机上安装 gcc、libx11-dev、Python 3、x11-utils 和 util-linux，然后在该目录执行以下命令。

```sh
gcc -O2 xnj-view.c -lX11 -o xnj-view
gcc -O2 focus.c -lX11 -o focus
chmod 700 xnj-win watch
install -Dm644 xnj-win.desktop ~/.local/share/applications/xnj-win.desktop
```

view-test.c 仅供窗口输入测试。reference 下的文件用于部署阶段。Input.cmd 依赖事先放入 C:\xnj 的 [virtio-win](https://github.com/virtio-win/virtio-win-pkg-scripts) Windows 11 ARM64 vioinput 文件。power.py 读取离线 SYSTEM.cold 文件，在新文件 SYSTEM.stable 中禁用快速启动。
