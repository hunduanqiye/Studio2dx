param(
    [string]$BuildDir = "build",
    [string]$QtRoot = "D:/Qt/6.9.2/mingw_64",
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

function Resolve-VsDevCmd {
    if ($env:COCOSEDITOR_VSDEVCMD) {
        return $env:COCOSEDITOR_VSDEVCMD
    }

    $candidates = @(
        "D:/Program Files/Microsoft Visual Studio/18/Community/Common7/Tools/VsDevCmd.bat",
        "D:/Program Files/Microsoft Visual Studio/17/Community/Common7/Tools/VsDevCmd.bat",
        "C:/Program Files/Microsoft Visual Studio/2026/Community/Common7/Tools/VsDevCmd.bat",
        "C:/Program Files/Microsoft Visual Studio/2022/Community/Common7/Tools/VsDevCmd.bat"
    )
    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) {
            return $candidate
        }
    }

    return $null
}

function Resolve-MsvcExePath {
    param(
        [string]$RepoRoot,
        [string]$PresetName
    )

    $candidates = @(
        (Join-Path $RepoRoot "out/build/$PresetName/CocosEditor.exe")
    )

    if ($PresetName -match "-debug$") {
        $candidates += (Join-Path $RepoRoot ("out/build/{0}/CocosEditor.exe" -f ($PresetName -replace "-debug$", "-Debug")))
    }

    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) {
            return $candidate
        }
    }

    return $candidates[0]
}

$repoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$resolvedQtRoot = Resolve-QtRoot -ConfiguredQtRoot $QtRoot
$qtBaseDir = Resolve-QtBaseDir -ResolvedQtRoot $resolvedQtRoot
$buildScript = Join-Path $repoRoot "build.ps1"

if ($Mode -eq "Auto") {
    $resolvedMode = "Mingw"
    if (Resolve-VsDevCmd) {
        $resolvedMode = "Msvc"
    }
} else {
    $resolvedMode = $Mode
}

if ($resolvedMode -eq "Msvc") {
    $exePath = Resolve-MsvcExePath -RepoRoot $repoRoot -PresetName $Preset
    if (-not (Test-Path $exePath)) {
        & $buildScript -BuildDir $BuildDir -QtRoot $resolvedQtRoot -Mode Msvc -Preset $Preset
        $exePath = Resolve-MsvcExePath -RepoRoot $repoRoot -PresetName $Preset
    }
    if (-not (Test-Path $exePath)) {
        throw "CocosEditor executable not found after MSVC build: $exePath"
    }
    & $exePath
    exit $LASTEXITCODE
}

$exePath = Join-Path $repoRoot "$BuildDir/CocosEditor.exe"
if ($resolvedQtRoot -match 'mingw') {
    Add-PathIfExists -PathEntry (Resolve-MingwBin -QtBaseDir $qtBaseDir)
}

Add-PathIfExists -PathEntry (Join-Path $resolvedQtRoot "bin")

if (-not (Test-Path $resolvedQtRoot)) {
    throw "Qt root not found: $resolvedQtRoot"
}

if (-not (Test-Path $exePath)) {
    & $buildScript -BuildDir $BuildDir -QtRoot $resolvedQtRoot -Mode Mingw -Preset $Preset
}

& $exePath
