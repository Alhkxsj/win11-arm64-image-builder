#!/system/bin/sh
# KernelSU late_start. The static binary drops privilege before any request.
# This does not boot the guest or depend on a logged-in terminal.
export PATH=/system/bin
cd /data/local/xnj || exit 1
[ -x ./xnj ] || exit 1
/system/bin/nohup /system/bin/setsid /data/local/xnj/xnj serve </dev/null >/dev/null 2>&1 &
