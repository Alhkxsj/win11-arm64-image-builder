# xnj 原生 Android 运行版

## 日常操作

打开「xnj 桌面」，选 4 核，点「启动 Windows」。默认内存 4096 MiB，屏幕 1280 × 720。启动菜单约等 30 秒，欢迎页可能再等几分钟。出现系统准备工具时选「取消」。侧栏的「开始」发送 Windows 键，「收起」只把应用放到后台。关机时点「安全选项」发送 Ctrl+Alt+Del，再点右下角电源按钮，选择「关机」，等应用回到核数选择页再点启动。收起、锁屏和关闭 App 后虚拟机仍可能运行。

首次打开默认 4 核。2 核适合兼容性测试，5 至 8 核用于实验。启动时先在本机 CPU 0 至 3 上完成握手，Windows 确认全部处理器和屏障后才展开绑定。上线 110 秒后，若 15 秒没有输入，主核转到 CPU 4，副核共享 CPU 1。触控或按键恢复分开调度。此模式会限制后台计算吞吐量，仍有约一个物理核或更多的开销。未验证长期续航。桌面不含音频、联网或 Android 软键盘。

## 启动和权限

本机普通 adb shell 被拒绝打开 /dev/gzvm。KernelSU 的 /data/adb/service.d/90-xnj.sh 在开机时只准备服务。等待首次解锁后再用 App。手机无需安装 Debian、Termux、Python 或 X11。手机保留 KernelSU、GenieZone 和随包的 ARM64 运行库。APK 没有 root 授权。原生命令在连接 App 和启动虚拟机前切换到本机已验证的 UID 1000、GID 60000，清空附加组，设置 NoNewPrivs。该 UID 是 Android system 身份，进程仍在 KernelSU 的 SELinux 域，权限高于一般应用，只在受控测试设备使用。没有修改 SELinux 策略。服务检查本地套接字对端 UID 和已安装包的数据目录属主，启动请求只有一个字节的核数。重新安装后 UID 变化需手工重新配对。启动器不接收路径和 shell 命令。

授权的 Android 终端也能直接运行下列命令。前台命令运行期间保持终端打开。App 会自动连接。

    su -c '/data/local/xnj/xnj run 4'

服务未就绪时可手动运行已经部署的脚本。重复运行受锁保护。

    su -c '/system/bin/sh /data/adb/service.d/90-xnj.sh'

检查最近一次启动，留意 TIMER、PSCI handoff、KeNumberProcessors、KiBarrierWait、schedule 和正常关机的 status 0。

    su -c 'cd /data/local/xnj && cd "$(cat state/latest)" && tail -40 kd.log'

## 本机布局与恢复

- /data/local/xnj 由 root 持有。xnj、watch、service.sh 可执行。lib 下是 ld-linux-aarch64.so.1、libc.so.6、libm.so.6、libgcc_s.so.1、libcap.so.2。secondary.fd 为 UTC+8 和副核固件。pmu.bin 与 build-pmu.sh 的目标哈希一致。android.uid 存储 pm list packages -U org.xnj.console 对应的十进制 UID。目录和代码不得向普通应用开放写权限。
- /data/local/xnj/state 仅运行账户可写。active.qcow2 从旧四核工作盘复制。/data/misc_ce/0/xnj 下 installed.qcow2、checkpoint.qcow2 各复制一份，windows.qcow2 复用原有基盘的硬链接。只对副本重新指定父路径，从可写层到父层按上述顺序链接。Windows 工作盘独立写入。三层父盘以只读方式打开，切勿原地修改任何父盘。不能只移动其中一层。旧版的单核和多核盘及启动器仍在，切换前务必先关闭当前 Windows。两套启动器的锁只在各自版本内生效。
- 启动前要求可用空间大于 3000000 KiB。运行时低于约 1.8 GB 会中止，可能丢失写入。为快照、更新和应用保留额外空间。手机重启后不会自动启动 Windows。
- 停用时从 Windows 关机，确认 status 0。将 /data/adb/service.d/90-xnj.sh 移出 service.d，在确认没有来宾运行后重启手机，保留磁盘和运行目录。旧版 Debian 启动器可继续使用，旧盘不会包含本轮新增写入。不要卸载任何旧环境作为清理手段。
- 私人备份包仅供这台设备恢复。解压到电脑，先核对哈希。关机并停用服务后，按目录替换对应的程序文件，重新确认 android.uid 和权限，最后安装同签名 APK 并恢复启动脚本。包内无 Windows 镜像或签名密钥。运行库、固件和 PMU 兼容代码沿用本机已有版本及其许可。

## 构建与验证

在 WSL 的 phone-console 目录运行 native/build.sh /tmp/xnj。需要主机 C 编译器和 aarch64-linux-gnu-gcc。使用 python3 -m unittest -v 检查旧版输入和定时器参考代码。Android 构建方法沿用 ANDROID.md，使用 JDK 21 与 Android SDK 35。运行时只调用本机已验证的 watch，启动前应核对运行包的 SHA256SUMS。本地固件、系统盘、内存映射与 Windows 11 ARM64 26100.4349 绑定。内核调试和测试模式仍必需。不要直接升级内核后继续使用。

本机对照测试中 5、6、7、8 核均进入桌面，首次混合核心的五核初始化出现过 0x5C。改为同型号核心初始化后完成五核和八核同盘复测。原生 CLI 四核和 App 八核在独立运行目录进入桌面，触摸由 ADB 注入验证。通过收起和恢复验证重连。部分来宾驱动和服务仍有报错，八核对照测试记录过 WaaSMedicSvc 的 0xc000001d。从八核关机后切回四核时，netprofm 也发生过同样异常，这次约 4 分钟后出现桌面，约 6 分钟后任务栏可用。建议日常固定四核，切换核数后如遇黑屏请先等待，避免强制断电。当前设备上手动运行了与开机相同的脚本，未通过整机重启验证自启。仅用于隔离实验。

## 可选的无外部 KD 实验版本

以上说明中的 KD 要求适用于默认版本。使用 `native/build.sh /tmp/xnj-fw firmware` 单独构建实验版本。它只读映射画面和副核确认页，串口使用 sink，无调试输入和运行时 pmu.bin 依赖。它仍使用同一把虚拟机锁、空闲调度和 4096 MiB 内存。

实验版本读取 /data/local/xnj/win-26100.fd 和 /data/local/xnj/state/win-26100.qcow2。使用 edk2-aarch64-gzvm 的 GZVM_WIN26100_PMU 构建选项，配对独立的 Windows 11 ARM64 26100.4349 关机盘，在其启动项中关闭内核调试。保留默认启动盘和调试固件。不要让两个可写盘互为正在变化的父盘。系统更新后需重新验证固件对内核布局的检查。当前只验证了八核、4 GiB 的实验配置。

保留 kd.log 文件名以兼容已有工具。实验版本的 Firmware handoff 表示副核进入过固件入口，随后等待十秒再恢复调度，不能据此断言 Windows 已就绪。
