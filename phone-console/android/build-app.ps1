param([string]$BuildTools="$PSScriptRoot/android-15",[string]$Platform="$PSScriptRoot/android-35/android.jar")
$ErrorActionPreference="Stop"
Set-Location $PSScriptRoot
function Invoke-BuildStep($tool) { & $tool @args; if ($LASTEXITCODE -ne 0){throw "$tool failed"} }
$dest=Join-Path $PSScriptRoot "out"
New-Item -Type Directory -Force -Path $dest | Out-Null
Invoke-BuildStep "$BuildTools/aapt.exe" package -f -M AndroidManifest.xml -I $Platform -F "$dest/base.apk"
Invoke-BuildStep javac -encoding UTF-8 -source 8 -target 8 -classpath "$Platform" -d "$dest" Console.java
$classes=(Get-ChildItem "$dest/org/xnj/console/*.class").FullName
Invoke-BuildStep "$BuildTools/d8.bat" --min-api 29 --lib "$Platform" --output "$dest" @classes
Set-Location $dest
Invoke-BuildStep "$BuildTools/aapt.exe" add base.apk classes.dex
Invoke-BuildStep "$BuildTools/zipalign.exe" -f 4 base.apk aligned.apk
if (!(Test-Path xnj-debug.jks)){Invoke-BuildStep keytool -genkeypair -keystore xnj-debug.jks -storepass android -keypass android -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 3650 -dname 'CN=Android Debug,O=Android,C=US'}
Invoke-BuildStep "$BuildTools/apksigner.bat" sign --ks xnj-debug.jks --ks-pass pass:android --out xnj-console.apk aligned.apk
Invoke-BuildStep "$BuildTools/apksigner.bat" verify xnj-console.apk
