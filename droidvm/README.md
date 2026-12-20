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
