# Build a Windows installer (self-extracting EXE) using IExpress.
# Usage: powershell -ExecutionPolicy Bypass -File tools\make-setup.ps1

$ErrorActionPreference = "Stop"

$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$dist = Join-Path $root "dist"
$sed  = Join-Path $root "build\setup.sed"
$out  = Join-Path $root "PicoPointer-Setup.exe"

$files = @(
    "PicoPointer.exe",
    "PicoPointer-console.exe",
    "ctrl_software.jar",
    "install.bat",
    "duke.ico",
    "README.txt",
    "run-hidden.vbs",
    "uninstall.bat"
)

foreach ($f in $files) {
    if (-not (Test-Path (Join-Path $dist $f))) {
        throw "missing file: $f (run package.bat first)"
    }
}

$sb = New-Object System.Text.StringBuilder
[void]$sb.AppendLine("[Version]")
[void]$sb.AppendLine("Class=IEXPRESS")
[void]$sb.AppendLine("SEDVersion=3")
[void]$sb.AppendLine("[Options]")
[void]$sb.AppendLine("PackagePurpose=InstallApp")
[void]$sb.AppendLine("ShowInstallProgramWindow=0")
[void]$sb.AppendLine("HideExtractAnimation=1")
[void]$sb.AppendLine("UseLongFileName=1")
[void]$sb.AppendLine("InsideCompressed=0")
[void]$sb.AppendLine("CAB_FixedSize=0")
[void]$sb.AppendLine("CAB_ResvCodeSigning=0")
[void]$sb.AppendLine("RebootMode=N")
[void]$sb.AppendLine("InstallPrompt=")
[void]$sb.AppendLine("DisplayLicense=")
[void]$sb.AppendLine("FinishMessage=")
[void]$sb.AppendLine("TargetName=$out")
[void]$sb.AppendLine("FriendlyName=PicoPointer")
[void]$sb.AppendLine("AppLaunched=install.bat")
[void]$sb.AppendLine("PostInstallCmd=<None>")
[void]$sb.AppendLine("AdminQuietInstCmd=")
[void]$sb.AppendLine("UserQuietInstCmd=")
[void]$sb.AppendLine("SourceFiles=SourceFiles")
[void]$sb.AppendLine("[Strings]")
for ($i = 0; $i -lt $files.Count; $i++) {
    [void]$sb.AppendLine("FILE$i=$($files[$i])")
}
[void]$sb.AppendLine("[SourceFiles]")
[void]$sb.AppendLine("SourceFiles0=$dist\")
[void]$sb.AppendLine("[SourceFiles0]")
for ($i = 0; $i -lt $files.Count; $i++) {
    [void]$sb.AppendLine("%FILE$i%=")
}

if (-not (Test-Path (Join-Path $root "build"))) {
    New-Item -ItemType Directory -Path (Join-Path $root "build") | Out-Null
}
Set-Content -Path $sed -Value $sb.ToString() -Encoding ASCII
Write-Host "SED written: $sed"

if (Test-Path $out) { Remove-Item $out -Force }

$iexpress = Join-Path $env:WINDIR "System32\iexpress.exe"
& $iexpress /N /Q $sed
Start-Sleep -Seconds 2

if (Test-Path $out) {
    $len = (Get-Item $out).Length
    Write-Host ("[OK] PicoPointer-Setup.exe ({0:N1} KB)" -f ($len / 1KB))
    exit 0
} else {
    Write-Host "[ERROR] installer not produced"
    exit 1
}
