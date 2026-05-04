# Contributing

Thanks for contributing.

## Before You Start

- Read `AGENTS.md` and follow repository constraints.
- Read `requirements.md` and related docs under `docs/`.
- Keep scope aligned with current P0/MVP priorities.

## Local Build

1. Initialize submodules:
   `git submodule update --init --recursive`
2. Set Qt path:
   `set COCOSEDITOR_QT_ROOT=<QT_ROOT>` (Windows `cmd`)
   or
   `$env:COCOSEDITOR_QT_ROOT = '<QT_ROOT>'` (PowerShell)
3. Build:
   `.\build.ps1`

## Pull Request Checklist

- Build succeeds locally.
- JSON/runtime compatibility rules are kept (`formatVersion = 1`, `loadFromJson(path)`, relative resource paths).
- Unknown JSON fields/control types handling is preserved.
- No local machine paths, temp files, build outputs, or generated export artifacts are committed.
- Documentation is updated when behavior or contracts change.
