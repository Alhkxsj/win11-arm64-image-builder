# =====================================================================
# windows_build_gzvm.ps1 — Route A (x64 Windows) entry for the DroidVM crosvm + GenieZone
#   (/dev/gzvm) profile. Same image pipeline as windows_build.ps1 (DISM offline apply +
#   driver injection + unattend + testsigning/EMS/SAC + SSH/RDP + .vmpkg), but it packs the
#   GZVM VM config (vms-gzvm.json) and embeds the GZVM UEFI firmware in the .vmpkg.
#
#   Requirements: x64 Windows (administrator), built-in dism/bcdboot/diskpart, qemu-img
#   (QEMU for Windows; set QEMU_IMG_INSTALL=1 to install it with winget without asking),
#   and the built EDK2-AARCH64-GZVM*.fd firmware (see below).
#   Usage:  powershell -ExecutionPolicy Bypass -File windows_build_gzvm.ps1
#
#   Firmware: by default the built FD is looked up beside this repo, the crosvm variant's
#   output directory first (the firmware side renamed the platform/output dir), then the
#   older one:
#       ..\edk2-aarch64-gzvm\Build\ArmVirtGzvmCrosvm-AArch64\RELEASE_GCC5\FV\EDK2-AARCH64-GZVM-CROSVM.fd
#       ..\edk2-aarch64-gzvm\Build\ArmVirtGzvmCrosvm-AArch64\RELEASE_GCC5\FV\edk2-aarch64-gzvm-crosvm.fd
#       ..\edk2-aarch64-gzvm\Build\ArmVirtGzvm-AArch64\RELEASE_GCC5\FV\EDK2-AARCH64-GZVM-CROSVM.fd
#       ..\edk2-aarch64-gzvm\Build\ArmVirtGzvm-AArch64\RELEASE_GCC5\FV\EDK2-AARCH64-GZVM.fd
#   Override with  $env:GZVM_FIRMWARE = "D:\path\EDK2-AARCH64-GZVM-CROSVM.fd"  (relative to
#   this repo root), or set $env:GZVM_NO_FIRMWARE = "1" to pack without embedding it.
#   The embedded FD becomes manifest.boots[kind=uefi] and the importer points
#   boot.uefi.firmware at the extracted boot\EDK2-AARCH64-GZVM-CROSVM.fd, so the target does
#   not need the file at the placeholder path in vms-gzvm.json.
# =====================================================================
$ErrorActionPreference = 'Stop'
Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass -Force
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
        ).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    # Relaunch elevated. UAC starts the child in System32 whatever the caller's directory was, so hand the
    # current directory over on the command line and cd back to it before the script runs.
    $cwd = (Get-Location).ProviderPath.Replace("'", "''")
    $me = $PSCommandPath.Replace("'", "''")
    Start-Process powershell "-NoExit -ExecutionPolicy Bypass -Command `"Set-Location -LiteralPath '$cwd'; & '$me'`"" -Verb RunAs
    exit
}

$ROOT = Split-Path $PSScriptRoot -Parent

# --- Inputs (same as windows_build.ps1; edit here) ------------------------------------------
$env:SRC_ISO       = "%USERPROFILE%\Downloads\SW_DVD9_Win_Pro_11_25H2_Arm64_English_Pro_Ent_EDU_N_MLF_X24-13111.ISO"
# $env:IMAGE_INDEX = "1"
$env:OUT_QCOW      = "win11-droidvm-gzvm.qcow2"
$env:OUT_VMPKG     = "win11-droidvm-gzvm.vmpkg"
$env:DRIVERS_DIR   = "https://github.com/HuJK/gunyah-guest-drivers-windows/releases/download/dev/gunyah-arm64-drivers.zip"
$env:OPENSSH_SRC   = "https://github.com/PowerShell/Win32-OpenSSH/releases/download/10.0.0.0p2-Preview/OpenSSH-ARM64-v10.0.0.0.msi"

$env:DVM_USERNAME      = "USER"
$env:DVM_PASSWORD      = "DroidVM"
$env:SSH_PUBKEY        = "ssh-ed25519 AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA root@ReplaceMe"

$env:DISK_SIZE_MB      = "40960" # 40GB
$env:VMPKG_COMPRESSION = "auto"
$env:EMS_SAC_SOURCE    = "online"   # first boot needs network for the interactive SAC> FoD; or point at a FoD ISO/folder

# GZVM VM profile: crosvm + geniezone, protected_normal, 1 vCPU, swiotlb=0, no PMU/hugepages,
# simplefb + SBSA console, no USB/RNG/sound, vars_enabled=false (in-RAM EmuVariableFvb).
$env:VMS_JSON       = "vms-gzvm.json"

# GZVM drivers: only what this profile's devices need. viostor (virtio-blk disk) and vioinput
# (simplefb input) are boot-critical; NetKVM for the vms-gzvm.json NIC. rdmapool/pvmpower are
# Gunyah pVM-only (ROOT\PVMPOWER is not created because pvmpower is not installed); vioscsi /
# viofs have no matching device in this profile. Add "viosnd" if you re-enable VIRTIO_SOUND.
$env:DRIVER_DIR     = "ZIP/drivers"
$env:DRIVER_INSTALL = "viostor vioinput NetKVM"
$env:DRIVER_CERT    = "ZIP/DroidVM_Test.cer"

$env:PATH        = "C:\Program Files\qemu;" + $env:PATH
$env:QEMU_IMG_INSTALL = "1"

# --- UEFI firmware to embed in the .vmpkg ---------------------------------------------------
# The crosvm variant FD is built as EDK2-AARCH64-GZVM-CROSVM.fd; try it first, then the
# legacy name. GZVM_FIRMWARE overrides the lookup; GZVM_NO_FIRMWARE=1 skips embedding
# and leaves vms-gzvm.json's boot.uefi.firmware placeholder in place (then the importer strips
# it as host access unless the user accepts host access and pushes the FD to that path).
$fw = if ($env:GZVM_FIRMWARE) { $env:GZVM_FIRMWARE } else { "" }
$fw = [Environment]::ExpandEnvironmentVariables($fw)
if ($fw -and -not [IO.Path]::IsPathRooted($fw)) { $fw = Join-Path $PSScriptRoot $fw }
if (-not $fw -and -not ($env:GZVM_NO_FIRMWARE -match '^(1|true|yes|on)$')) {
    $candidates = @(
        (Join-Path $ROOT "edk2-aarch64-gzvm\Build\ArmVirtGzvmCrosvm-AArch64\RELEASE_GCC5\FV\EDK2-AARCH64-GZVM-CROSVM.fd"),
        (Join-Path $ROOT "edk2-aarch64-gzvm\Build\ArmVirtGzvmCrosvm-AArch64\RELEASE_GCC5\FV\edk2-aarch64-gzvm-crosvm.fd"),
        (Join-Path $ROOT "edk2-aarch64-gzvm\Build\ArmVirtGzvm-AArch64\RELEASE_GCC5\FV\EDK2-AARCH64-GZVM-CROSVM.fd"),
        (Join-Path $ROOT "edk2-aarch64-gzvm\Build\ArmVirtGzvm-AArch64\RELEASE_GCC5\FV\EDK2-AARCH64-GZVM.fd")
    )
    foreach ($c in $candidates) {
        if (Test-Path -LiteralPath $c -PathType Leaf) { $fw = $c; break }
    }
}
if ($fw -and -not (Test-Path -LiteralPath $fw -PathType Leaf)) {
    Write-Host "[gzvm] GZVM_FIRMWARE not found: $fw" -ForegroundColor Yellow
    $fw = ""
}
if ($fw) {
    $env:VMPKG_FIRMWARE = $fw
    Write-Host "[gzvm] embedding UEFI firmware: $fw" -ForegroundColor Cyan
} else {
    Remove-Item Env:VMPKG_FIRMWARE -ErrorAction SilentlyContinue
    if ($env:GZVM_NO_FIRMWARE -match '^(1|true|yes|on)$') {
        Write-Host "[gzvm] GZVM_NO_FIRMWARE set -> packing without an embedded firmware" -ForegroundColor Yellow
    } else {
        Write-Host "[gzvm] WARNING: no EDK2-AARCH64-GZVM*.fd found under ..\edk2-aarch64-gzvm" -ForegroundColor Yellow
        Write-Host "[gzvm]          packing without an embedded firmware; build/set GZVM_FIRMWARE, or push the FD to the placeholder path and accept host access on import" -ForegroundColor Yellow
    }
}

Write-Host "==== DroidVM Windows builder: crosvm + GenieZone (GZVM) profile ====" -ForegroundColor Cyan
& "$PSScriptRoot\windows\build.ps1"
