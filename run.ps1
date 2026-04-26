param(
    [string]$BuildDir = "build",
    [string]$QtRoot = "D:/Qt/6.9.2/mingw_64"
)

$ErrorActionPreference = "Stop"

function Add-PathIfExists {
    param([string]$PathEntry)

    if (-not $PathEntry) {
        return
    }

    if (Test-Path $PathEntry) {
        $currentEntries = $env:PATH -split ';'
        if ($currentEntries -notcontains $PathEntry) {
            $env:PATH = "$PathEntry;$env:PATH"
        }
    }
}

function Resolve-QtRoot {
    param([string]$ConfiguredQtRoot)

    if ($env:COCOSEDITOR_QT_ROOT) {
        return $env:COCOSEDITOR_QT_ROOT
    }

    return $ConfiguredQtRoot
}

function Resolve-QtBaseDir {
    param([string]$ResolvedQtRoot)

    return (Split-Path (Split-Path $ResolvedQtRoot -Parent) -Parent)
}

function Resolve-MingwBin {
    param([string]$QtBaseDir)

    if ($env:COCOSEDITOR_MINGW_BIN) {
        return $env:COCOSEDITOR_MINGW_BIN
    }

    $candidate = Get-ChildItem (Join-Path $QtBaseDir "Tools") -Directory -Filter "mingw*_64" -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending |
        Select-Object -First 1

    if ($candidate) {
        return (Join-Path $candidate.FullName "bin")
    }

    return $null
}

$repoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$resolvedQtRoot = Resolve-QtRoot -ConfiguredQtRoot $QtRoot
$qtBaseDir = Resolve-QtBaseDir -ResolvedQtRoot $resolvedQtRoot
$buildScript = Join-Path $repoRoot "build.ps1"
$exePath = Join-Path $repoRoot "$BuildDir/CocosEditor.exe"

if ($resolvedQtRoot -match 'mingw') {
    Add-PathIfExists -PathEntry (Resolve-MingwBin -QtBaseDir $qtBaseDir)
}

Add-PathIfExists -PathEntry (Join-Path $resolvedQtRoot "bin")

if (-not (Test-Path $resolvedQtRoot)) {
    throw "Qt root not found: $resolvedQtRoot"
}

if (-not (Test-Path $exePath)) {
    & $buildScript -BuildDir $BuildDir -QtRoot $resolvedQtRoot
}

& $exePath
