$ErrorActionPreference="Stop"
$src=$PSScriptRoot
$sdk="$env:LOCALAPPDATA\Android\Sdk"
$bt="$sdk\build-tools\36.0.0"
$platform="$sdk\platforms\android-37.0\android.jar"
$k="C:\Program Files\Android\Android Studio\plugins\Kotlin\kotlinc"
$w=Join-Path $env:TEMP ("ble-apk-"+[guid]::NewGuid())
New-Item -ItemType Directory "$w/dex" -Force | Out-Null
function run($exe,$arguments) { & $exe @arguments; if($LASTEXITCODE -ne 0){throw "$exe failed"} }
run "$k/bin/kotlinc.bat" @("$src/Main.kt","$src/CaptureService.kt","$src/CompassService.kt","-classpath",$platform,"-jvm-target","1.8","-d","$w/app.jar")
run "$bt/d8.bat" @("--min-api","31","--lib",$platform,"--output","$w/dex","$w/app.jar","$k/lib/kotlin-stdlib.jar")
run "$bt/aapt2.exe" @("compile","--dir","$src/res","-o","$w/resources.zip")
run "$bt/aapt2.exe" @("link","$w/resources.zip","-o","$w/base.apk","--manifest","$src/AndroidManifest.xml","-I",$platform)
Push-Location "$w/dex"
try {run "$bt/aapt.exe" @("add","$w/base.apk","classes.dex")} finally {Pop-Location}
run "$bt/zipalign.exe" @("-f","4","$w/base.apk","$w/aligned.apk")
$key="$env:USERPROFILE\.android\debug.keystore"
if(!(Test-Path $key)){
 New-Item -ItemType Directory -Force (Split-Path $key) | Out-Null
 run "keytool" @("-genkeypair","-keystore",$key,"-storepass","android","-keypass","android","-alias","androiddebugkey","-keyalg","RSA","-validity","10000","-dname","CN=Android Debug")
}
$out="$src/../bin/DeviceManager.apk"
run "$bt/apksigner.bat" @("sign","--ks",$key,"--ks-key-alias","androiddebugkey","--ks-pass","pass:android","--out",$out,"$w/aligned.apk")
run "$bt/apksigner.bat" @("verify","--verbose",$out)



