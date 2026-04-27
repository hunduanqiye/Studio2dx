param(
    [string]$BuildDir = "build",
    [string]$OutputDir = "dist"
)

$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$buildPath = Join-Path $root $BuildDir
$outputPath = Join-Path $root $OutputDir
$appPath = Join-Path $buildPath "CocosEditor.exe"

if (-not (Test-Path $appPath)) {
    throw "CocosEditor.exe was not found. Run .\build.ps1 first."
}

$packagePath = Join-Path $outputPath "CocosEditor"
New-Item -ItemType Directory -Force -Path $packagePath | Out-Null

Copy-Item -Force -Path $appPath -Destination (Join-Path $packagePath "CocosEditor.exe")

$qtRoot = $env:COCOSEDITOR_QT_ROOT
if ([string]::IsNullOrWhiteSpace($qtRoot)) {
    $qtRoot = "D:/Qt/6.9.2/mingw_64"
}

$deployTool = Join-Path $qtRoot "bin/windeployqt.exe"
if (Test-Path $deployTool) {
    & $deployTool (Join-Path $packagePath "CocosEditor.exe")
} else {
    Write-Warning "windeployqt.exe was not found under $qtRoot. Qt runtime files were not copied."
}

Write-Host "Package written to $packagePath"
