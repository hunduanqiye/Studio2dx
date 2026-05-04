param(
    [string]$BuildDir = "build",
    [string]$QtRoot = "",
    [string]$Generator = "Ninja",
    [ValidateSet("Auto", "Mingw", "Msvc")]
    [string]$Mode = "Auto",
    [string]$Preset = "x64-debug"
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

    if (-not [string]::IsNullOrWhiteSpace($ConfiguredQtRoot)) {
        return $ConfiguredQtRoot
    }

    throw "Qt root is not configured. Pass -QtRoot or set COCOSEDITOR_QT_ROOT."
}

function Resolve-VsDevCmd {
    if ($env:COCOSEDITOR_VSDEVCMD) {
        return $env:COCOSEDITOR_VSDEVCMD
    }

    # Prefer vswhere for portable detection on public/open-source environments.
    $vsWhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
    if (Test-Path $vsWhere) {
        $installPath = & $vsWhere -latest -products * -requires Microsoft.Component.MSBuild -property installationPath 2>$null
        if ($LASTEXITCODE -eq 0 -and -not [string]::IsNullOrWhiteSpace($installPath)) {
            $candidate = Join-Path $installPath "Common7/Tools/VsDevCmd.bat"
            if (Test-Path $candidate) {
                return $candidate
            }
        }
    }

    $legacyCandidates = @(
        "C:/Program Files/Microsoft Visual Studio/2022/Community/Common7/Tools/VsDevCmd.bat",
        "C:/Program Files/Microsoft Visual Studio/2022/Professional/Common7/Tools/VsDevCmd.bat",
        "C:/Program Files/Microsoft Visual Studio/2022/Enterprise/Common7/Tools/VsDevCmd.bat"
    )
    foreach ($candidate in $legacyCandidates) {
        if (Test-Path $candidate) {
            return $candidate
        }
    }

    return $null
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

function Resolve-NinjaBin {
    param([string]$QtBaseDir)

    if ($env:COCOSEDITOR_NINJA_BIN) {
        return $env:COCOSEDITOR_NINJA_BIN
    }

    $candidate = Join-Path $QtBaseDir "Tools/Ninja"
    if (Test-Path $candidate) {
        return $candidate
    }

    return $null
}

function Resolve-CMakeBin {
    param([string]$QtBaseDir)

    if ($env:COCOSEDITOR_CMAKE_BIN) {
        return $env:COCOSEDITOR_CMAKE_BIN
    }

    $candidate = Join-Path $QtBaseDir "Tools/CMake_64/bin"
    if (Test-Path $candidate) {
        return $candidate
    }

    return $null
}

$repoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$resolvedQtRoot = Resolve-QtRoot -ConfiguredQtRoot $QtRoot
$qtBaseDir = Resolve-QtBaseDir -ResolvedQtRoot $resolvedQtRoot
$qt6Dir = Join-Path $resolvedQtRoot "lib/cmake/Qt6"

Add-PathIfExists -PathEntry (Resolve-CMakeBin -QtBaseDir $qtBaseDir)
Add-PathIfExists -PathEntry (Resolve-NinjaBin -QtBaseDir $qtBaseDir)

if ($resolvedQtRoot -match 'mingw') {
    Add-PathIfExists -PathEntry (Resolve-MingwBin -QtBaseDir $qtBaseDir)
}

Add-PathIfExists -PathEntry (Join-Path $resolvedQtRoot "bin")

if (-not (Test-Path $resolvedQtRoot)) {
    throw "Qt root not found: $resolvedQtRoot"
}

if (-not (Test-Path $qt6Dir)) {
    throw "Qt6 CMake package not found: $qt6Dir"
}

if ($Mode -eq "Auto") {
    $resolvedMode = "Mingw"
    if (Resolve-VsDevCmd) {
        $resolvedMode = "Msvc"
    }
} else {
    $resolvedMode = $Mode
}

if ($resolvedMode -eq "Msvc") {
    $vsDevCmd = Resolve-VsDevCmd
    if (-not $vsDevCmd) {
        throw "VS Dev Command script not found. Set COCOSEDITOR_VSDEVCMD or install Visual Studio Build Tools."
    }

    if ($resolvedQtRoot -notmatch "msvc") {
        Write-Warning "Mode=Msvc but QtRoot does not look like an MSVC kit: $resolvedQtRoot"
    }

    $cmd = "`"$vsDevCmd`" -arch=x64 -host_arch=x64 && cmake --preset $Preset -DQt6_DIR=`"$qt6Dir`" -DCMAKE_PREFIX_PATH=`"$resolvedQtRoot`" && cmake --build --preset $Preset"
    & cmd /c $cmd
    if ($LASTEXITCODE -ne 0) {
        throw "MSVC preset build failed (preset=$Preset)."
    }
    return
}

cmake -S $repoRoot -B (Join-Path $repoRoot $BuildDir) -G $Generator -DQt6_DIR=$qt6Dir
cmake --build (Join-Path $repoRoot $BuildDir)
