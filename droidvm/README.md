# Phone placement for GenieZone

Tested command generation against DroidVM-Daemon 04464221d0adaa6e67a10e5a8c69df59e4dadd4e.
Apply phone-placement.patch with git apply from that daemon checkout.
Rebuild the daemon and the Android crosvm binary together. Do not install
the glibc lab binary into the app. Import the 8-core 4096 MiB profile with
gzvm_phone_placement enabled. The daemon passes GZVM_PHONE_PLACEMENT=1.
Changing the VM name does not affect placement. Set the key to false to
disable placement. This does not disable firmware idle hints.
Older daemons ignore the setting. The APK and Android display require
separate device validation.

### WinRE lab (ARM64 26100.4187)

Use disposable overlays only. Retain the original ESP, Windows volume and
firmware. The host needs wimlib-imagex and /usr/bin/python3 with hivex.
The firmware must handle both the installed Windows kernel and the recovery
kernel (edk2-aarch64-gzvm c19a3983b). Build the two files offline:

```
./prepare-winre-lab.sh Winre.wim viostor-dir vioinput-dir recovery.wim
/usr/bin/python3 winre-bcd.py BCD BCD.test
```

The WIM helper checks the stock SYSTEM hive and the tested driver files.
It stages viostor as a boot driver and loads vioinput before recenv.
The storage helper is specific to these files, not a general INF installer.
Use a clean disposable Windows disk overlay and replace its
Recovery/WindowsRE/Winre.wim and EFI/Microsoft/Boot/BCD with the outputs.
Use the BCD from the target ESP. Keep the VMM at eight CPUs. Only the
recovery loader receives numproc=1. Optional --boot-once requests the
recovery menu on the next boot. Omit it to test automatic recovery.
Startup Repair can rewrite boot files, so inspect the resulting BCD again
before reusing any repaired overlay.

On MT6991, two interrupted Windows starts triggered Preparing Automatic
Repair without --boot-once. WinRE opened the options menu. Select
Troubleshoot > Advanced options > Startup Repair to start diagnosis.
This test does not demonstrate unattended repair.
