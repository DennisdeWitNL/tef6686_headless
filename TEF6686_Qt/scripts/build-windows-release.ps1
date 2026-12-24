# Derived from qt-radio/scripts/build-windows-release.ps1
#   scripts\build-windows-release.cmd
#   scripts\build-windows-release.cmd -QtDir C:\Qt\6.11.1\mingw_64 -Clean -CreateZip
# Output: dist\windows\TEF6686Display.exe with everything it needs next to it.
param(
    [string]$QtDir = $env:QT_DIR,
    [string]$CmakeExe = $env:CMAKE_EXE,
    [string]$MingwBinDir = $env:MINGW_BIN_DIR,
    [string]$BuildDir = "",
    [string]$DistDir = "",
    [switch]$Clean,
    [switch]$CreateZip,
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$AppName = "TEF6686Display"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if ($BuildDir -eq "") { $BuildDir = Join-Path $RepoRoot "build-release-windows" }
if ($DistDir -eq "") { $DistDir = Join-Path $RepoRoot "dist\windows" }

function Fail($Message) {
    Write-Host "error: $Message" -ForegroundColor Red
    exit 1
}

function Info($Message) {
    Write-Host "==> $Message"
}

function Test-QtDir($Candidate) {
    return (Test-Path (Join-Path $Candidate "bin\windeployqt.exe")) -and
        (Test-Path (Join-Path $Candidate "lib\cmake\Qt6SerialPort\Qt6SerialPortConfig.cmake"))
}

function Resolve-QtDir {
    $Hint = "Open C:\Qt\MaintenanceTool.exe, choose Add or remove components, and tick Qt Serial Port under your Qt version (Additional Libraries)."
    if (-not [string]::IsNullOrWhiteSpace($QtDir)) {
        if (Test-QtDir $QtDir) { return (Resolve-Path $QtDir).Path }
        Fail "No windeployqt.exe or no Qt Serial Port module in $QtDir. $Hint"
    }
    $Kits = @()
    foreach ($Root in @("C:\Qt", (Join-Path $env:USERPROFILE "Qt"))) {
        if (Test-Path $Root) {
            $Kits += @(Get-ChildItem -Path $Root -Directory | Where-Object { $_.Name -match '^6\.\d+\.\d+$' } |
                Sort-Object { [version]$_.Name } -Descending |
                ForEach-Object { Get-ChildItem -Path $_.FullName -Directory } |
                Where-Object { $_.Name -match '^(mingw_64|msvc\d+_64)$' })
        }
    }
    foreach ($Kit in $Kits) {
        if (Test-QtDir $Kit.FullName) { return $Kit.FullName }
    }
    if ($Kits.Count -gt 0) { Fail "Qt was found ($($Kits[0].FullName)), but without the Serial Port module. $Hint" }
    Fail "Qt was not found. Install Qt 6 with a mingw_64 or msvc2022_64 kit, or pass -QtDir C:\Qt\6.x.x\mingw_64."
}

function Find-Tool([string]$Name, [string[]]$Candidates) {
    $Command = Get-Command $Name -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($Command) { return $Command.Source }
    foreach ($Candidate in $Candidates) {
        if (Test-Path $Candidate) { return (Resolve-Path $Candidate).Path }
    }
    return ""
}

function Invoke-Checked([string]$Exe, [string[]]$Arguments) {
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { Fail "$(Split-Path -Leaf $Exe) failed with exit code $LASTEXITCODE" }
}

$Qt = Resolve-QtDir
$QtTools = Join-Path (Split-Path -Parent (Split-Path -Parent $Qt)) "Tools"
$IsMingw = (Split-Path -Leaf $Qt) -like "mingw*"

if ([string]::IsNullOrWhiteSpace($CmakeExe)) {
    $CmakeExe = Find-Tool "cmake.exe" @((Join-Path $QtTools "CMake_64\bin\cmake.exe"), "C:\Program Files\CMake\bin\cmake.exe")
}
if ($CmakeExe -eq "" -or -not (Test-Path $CmakeExe)) {
    Fail "cmake.exe was not found. Install CMake with the Qt MaintenanceTool, or pass -CmakeExe."
}

Info "Qt: $Qt"
Info "CMake: $CmakeExe"

if ($Clean) {
    Info "Cleaning previous release build and dist output"
    foreach ($Dir in @($BuildDir, $DistDir)) {
        if (Test-Path $Dir) { Remove-Item -Recurse -Force $Dir }
    }
}

$ConfigureArgs = @("-S", $RepoRoot, "-B", $BuildDir, "-DCMAKE_PREFIX_PATH=$Qt")
if ($IsMingw) {
    # The compiler has to be the one Qt was built with, so not a MinGW that happens to be in PATH
    if ([string]::IsNullOrWhiteSpace($MingwBinDir)) {
        $Found = Get-ChildItem -Path $QtTools -Directory -Filter "mingw*_64" -ErrorAction SilentlyContinue |
            Where-Object { Test-Path (Join-Path $_.FullName "bin\g++.exe") } |
            Sort-Object Name -Descending | Select-Object -First 1
        if ($Found) { $MingwBinDir = Join-Path $Found.FullName "bin" }
    }
    if ([string]::IsNullOrWhiteSpace($MingwBinDir) -or -not (Test-Path (Join-Path $MingwBinDir "g++.exe"))) {
        Fail "MinGW g++.exe was not found. Install MinGW with the Qt MaintenanceTool, or pass -MingwBinDir."
    }
    $Ninja = Find-Tool "ninja.exe" @((Join-Path $QtTools "Ninja\ninja.exe"))
    if ($Ninja -eq "") { Fail "ninja.exe was not found. Install Ninja with the Qt MaintenanceTool." }
    Info "MinGW: $MingwBinDir"
    $env:PATH = "$MingwBinDir;$env:PATH"
    $ConfigureArgs += @("-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_MAKE_PROGRAM=$Ninja",
        "-DCMAKE_CXX_COMPILER=$(Join-Path $MingwBinDir 'g++.exe')")
} else {
    $ConfigureArgs += @("-A", "x64")
}
$env:PATH = "$(Join-Path $Qt 'bin');$env:PATH"

Info "Configuring Release build"
Invoke-Checked $CmakeExe $ConfigureArgs
Info "Building $AppName"
Invoke-Checked $CmakeExe @("--build", $BuildDir, "--config", "Release", "--parallel")

if (-not $SkipTests) {
    Info "Running tests"
    $env:QT_QPA_PLATFORM = "offscreen"
    Invoke-Checked (Join-Path (Split-Path -Parent $CmakeExe) "ctest.exe") @("--test-dir", $BuildDir, "-C", "Release", "--output-on-failure")
    Remove-Item Env:QT_QPA_PLATFORM
}

$BuiltExe = @((Join-Path $BuildDir "$AppName.exe"), (Join-Path $BuildDir "Release\$AppName.exe")) |
    Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $BuiltExe) { Fail "Built executable was not found in $BuildDir." }

Info "Copying executable to dist"
New-Item -ItemType Directory -Force -Path $DistDir | Out-Null
$DistExe = Join-Path $DistDir "$AppName.exe"
Copy-Item -Force $BuiltExe $DistExe

Info "Deploying Qt DLLs, plugins, and compiler runtime"
Invoke-Checked (Join-Path $Qt "bin\windeployqt.exe") @("--release", "--compiler-runtime", "--no-translations", $DistExe)

if ($CreateZip) {
    $ZipPath = Join-Path (Split-Path -Parent $DistDir) "$AppName-win.zip"
    Info "Creating zip: $ZipPath"
    if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }
    Compress-Archive -Path (Join-Path $DistDir "*") -DestinationPath $ZipPath
}
Info "Done. Distribute the whole folder: $DistDir"
