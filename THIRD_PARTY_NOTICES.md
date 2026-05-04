# Third-Party Notices

This repository includes or references third-party code and assets.

## cocos2d-x (Submodule)

- Path: `third_party/cocos2d-x`
- Source: `https://github.com/hunduanqiye/colts`
- Integration mode: Git submodule
- License files: see `third_party/cocos2d-x/licenses/` and related files in that submodule.

## Qt

- Dependency: Qt 6 (framework/toolchain dependency)
- Project license compatibility: this repository is MIT-licensed, while Qt remains under its own license terms.
- Common open-source distribution mode: Qt under LGPL (for eligible modules) with dynamic linking.
- Distributor obligations: include Qt license notices/texts, keep user replacement/relink rights for LGPL components, and avoid shipping GPL-only Qt modules unless your distribution is GPL-compatible.
- If LGPL/GPL obligations cannot be met, use a Qt commercial license.

## Sample Assets

- Path: `samples/ResolutionAdaptDemo/res/ui/`
- Usage: demonstration and editor/runtime preview samples
- Licensing: keep only assets you are allowed to redistribute. If you add external assets, include their source and license in this file.

## Contributor Responsibility

When adding third-party dependencies or assets, include:

- upstream project/repository URL
- exact license name
- local path in this repository
- required attribution text (if any)
