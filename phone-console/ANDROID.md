# Windows 11 ARM64 多核与 Android 控制台

## 手机上怎么用

1. 在 Debian 桌面打开 **xnj Windows 11 · Android**，或以 zl 用户在 Debian 内运行下方命令。后端默认启用四核和 4096 MiB 内存，也可以传入 2 选择双核。命令行启动时保持终端运行。首次运行会在本地冷启动基线上创建独立的 smp.qcow2，后续复用。
2. 在手机打开 **xnj 桌面**，等待右侧显示“已连接”。画面为 1280×720，横屏居中。点按对应鼠标左键，拖动可移动窗口。侧栏提供开始、Esc、右键、上下滚动和收起。物理键盘使用扫描码。尚无多点触控、软键盘输入法和音频。
3. Windows 仍处于审核模式。出现“系统准备工具”时选**取消**。应用切后台后虚拟机继续运行，返回应用会重连。请在 Windows 开始菜单选择关机。系统请求重启后需重新打开后端。
4. 旧的 **xnj Windows 11 ARM64** 仍使用单核 X11 和原有 desktop.qcow2。两套启动器共用实例锁。先从 Windows 关机再切换，不可同时使用。

```sh
/home/zl/xnj-lab/xnj-android 4
```

查看最近一次多核测试状态可执行以下命令。

```sh
cd "$(cat /home/zl/xnj-lab/latest-smp)"
grep -E 'TIMER|CNTVCT|PSCI handoff|AP markers|KeNumberProcessors|Fatal System|Unhandled exception|status ' kd.log
tail -n 5 android.log
```

若显示等待主机，确认后端仍在运行并核对应用 UID。启动需要超过 3,000,000 KiB 空间，运行中低于 1.8 GB 会被强制终止，可能丢失数据。四核实测 CPU 占用高，建议短时间测试。不要移动正在使用的 qcow2 或父盘。run.*/active.qcow2 是硬链接。smp.qcow2 和 desktop.qcow2 使用同一只读父盘 installed.qcow2，两份桌面的写入相互独立。

## 构建与配对

- 以 [单核说明](README.md) 中的本地调试镜像、PMU 依赖和 watch 为基础。保留 uart.fd 作为回退。在 [EDK2 开发分支](https://github.com/AnyLaySys/edk2-aarch64-gzvm/commit/3e079c086fe09b07bfcd3bd63d15a5bf2451629b) 执行 `GZVM_SECONDARY=TRUE ./make-crosvm.sh RELEASE`，把生成的 CROSVM 固件命名为 secondary.fd。未指定该选项时不会分配副核启动页。
- 将此目录中的 local.py、android_bridge.py、xnj-android、xnj-android.desktop 和已准备的文件放到 /home/zl/xnj-lab。stable-phone.qcow2 应为已关闭 Windows 快速启动的冷启动副本，父盘路径指向手机的 installed.qcow2。它和其他系统盘需自行准备。
- 在 Windows 上使用 JDK 21 和 Android SDK Platform 35、Build Tools 35.0.0。运行 `pwsh -File android/build-app.ps1 -BuildTools C:\path\to\build-tools\35.0.0 -Platform C:\path\to\platforms\android-35\android.jar`。本地调试签名只用于测试，私钥保存在 android/out。安装 android/out/xnj-console.apk 后，用 `adb shell pm list packages -U org.xnj.console` 核对包名与 UID。
- 将核对过的十进制 UID 单独写入手机 /home/zl/xnj-lab/android.uid。重新安装或更换用户后重新核对。在 Debian 下执行 `chmod 700 xnj-android` 和 `install -Dm644 xnj-android.desktop ~/.local/share/applications/xnj-android.desktop`。
- 这是独立 Activity，未更改 DroidVM。Debian 端使用当前手机的 UID 1000，应用通过本机 Unix 套接字接收画面。桥接进程核对 APK UID、虚拟机程序、工作目录和内存大小。应用无需网络权限，休眠或切换应用时可能短暂重连。

## 实测与边界

本机 Windows 11 ARM64 26100.4349 的原始 CPU_ON64 返回 -2，随后触发 A0。实验固件为每个副核预留独立页，启动监控程序保存原始上下文和入口，副核恢复它们。控制器使用显式目标列表传送核间中断。参考了 [U-AVF 的 SMP 测试记录](https://github.com/dt0-imsyu/U-AVF/blob/2b8a8619c8e2d8e815d7f121fac993c2ba937198/docs/WINDOWS_SMP_PSCI_BOUNDARY_2026-10-11.md)。双核和四核的副核标记、Windows 内核计数及启动屏障均通过检查，四核命令行的 NUMBER_OF_PROCESSORS 为 4。

定时器在周期确认路径写入比较值后检查 ENABLE，已启用时清除 IMASK。timer-ack.S 是该段指令的可读源码。在 WSL 安装 binutils-aarch64-linux-gnu 后运行 `python3 -m unittest -v test_console`，可对比实际汇编结果并测试输入。四核实测 Windows 倒计时结束，系统时间持续前进。时间基准依然未和手机同步。PMU 读数回退至 CNTVCT，不能用于硬件性能分析。

仍依赖指定内核的内存兼容处理和串口调试。没有修改手机的 Android 内核、GenieZone 固件或磁盘中的 Windows 内核文件。内核升级后需重新验证。双核测试关机期间及四核首次启动期间观察到 Windows 后台服务非法指令异常，原因未确定。调试程序将用户态断点交由来宾处理。四核后来完成正常关机。尚未进行长期稳定性或续航测试。仅用于隔离的开发环境。
