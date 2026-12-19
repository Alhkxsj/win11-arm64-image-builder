# XNJ Native Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal** — 在 Android 本机从应用或命令行启动 Windows。
**Architecture** — KernelSU 只用于拉起固定的原生命令。降权后再处理本地请求。沿用已验证的 crosvm 和少量私有库。
**Tech Stack** — ARM64、C、Linux socket、Java。
**Spec** — docs/superpowers/specs/2026-12-20-xnj-native-design.md

## Global Constraints
Windows 26100.4349，4096 MiB，默认 4 核，可选 2 或 4 至 8 核。APK 不拿 root，不接受任意路径或命令，原始盘保持不变。手机不依赖 Debian、Termux、Python。

## Review Focus
- 非配对 UID 请求应拒绝。
- 非法核数应拒绝。
- 重复启动应复用现有实例。
- 空间不足或缺盘时拒绝新启动。
- App 退出释放输入，重连保留桌面。

### Task 1: 原生运行器
- [ ] 在 phone-console/native/test.c 验证身份、核数、空间、串口校验及调度转换，运行测试记录失败。
- [ ] 在 native/xnj.c、kd.h、build.sh 实现固定参数、独立磁盘链、来宾串口协议和调度。比对 local.py 的握手及计时结果。
- [ ] 运行主机测试、交叉编译，验证 Android shell 从独立目录启动并正常关机，提交运行器。

### Task 2: 受限服务和应用
- [ ] 复现旧版无启动按钮、退出来宾时进程消失，检查无权请求和重复启动。
- [ ] 在 native/service.sh、android/Console.java 和 AndroidManifest.xml 接入降权服务、核数选择、显示、输入与重连。
- [ ] 验证配对、重复启动、低空间拒绝、收起重连、触控恢复调度、关机和再次启动。提交控制台和服务。

### Task 3: 验收交付
- [ ] 在 phone-console/NATIVE.md 记录部署、回退、测试范围和限制。核对服务身份、程序哈希、内核日志和桌面截图，打包时排除用户磁盘和密钥。
