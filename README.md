# Qt 版 cocos2d-x 编辑器

基于 Qt 的 cocos2d-x 静态 UI/场景编辑器，目标是实现编辑器 JSON 导出与运行时 `loadFromJson(path)` 还原闭环。

## 快速开始

1. 初始化子模块：

```powershell
git submodule update --init --recursive
```

2. 设置 Qt 路径（必需）：

```powershell
$env:COCOSEDITOR_QT_ROOT = '<QT_ROOT>'
```

3. 构建与运行：

```powershell
.\build.ps1
.\run.ps1
```

4. 打包：

```powershell
.\package.ps1
```

## 构建模式

- `-Mode Auto`：自动优先使用 MSVC（检测到 `VsDevCmd` 时），否则回退到 MinGW。
- `-Mode Mingw`：仅编辑器流程，默认不启用 cocos2d-x runtime host。
- `-Mode Msvc`：支持 `CocosRuntimePreview`（F5 快速运行预览）。

示例：

```powershell
.\build.ps1 -Mode Mingw -QtRoot '<QT_MINGW_ROOT>'
.\build.ps1 -Mode Msvc -QtRoot '<QT_MSVC_ROOT>'
.\run.ps1 -Mode Auto
```

可选环境变量：

- `COCOSEDITOR_QT_ROOT`
- `COCOSEDITOR_VSDEVCMD`
- `COCOSEDITOR_CMAKE_BIN`
- `COCOSEDITOR_NINJA_BIN`
- `COCOSEDITOR_MINGW_BIN`

## 当前范围

当前以 [requirements.md](./requirements.md) 的 `P0`/`MVP` 为主线，重点闭环：

- 项目与文档管理
- 画布、节点树、Inspector 联动
- 静态 UI 控件编辑
- 动画时间轴/关键帧/曲线/事件轨道编辑与画布帧预览
- 预制体保存与插入
- JSON 导出与 runtime 还原

已支持控件：

- 基础：`Node`、`Sprite`、`ImageView`、`Button`、`Label`、`Layout`
- 增强：`ScrollView`、`ListView`、`PageView`、`LoadingBar`、`Slider`、`CheckBox`、`TextField`、`RichText`、`ParticleSystem`

默认不在当前主线：

- 动画 runtime action 闭环扩展
- 插件系统
- 团队协作
- 自定义控件注册产品化

## Runtime Preview

- `Static Preview`：Qt 侧静态预览。
- `Quick Run Preview (F5)`：导出临时 JSON，并由 `CocosRuntimePreview` 调用 `loadFromJson(path)` 验证运行时表现。

引擎来源（子模块）：

- path：`third_party/cocos2d-x`
- repo：`https://github.com/hunduanqiye/colts`
- branch：`master`

## 文档导航

推荐阅读顺序：

1. [requirements.md](./requirements.md)
2. [docs/project-format.md](./docs/project-format.md)
3. [docs/control-spec.md](./docs/control-spec.md)
4. [docs/interaction-spec.md](./docs/interaction-spec.md)
5. [docs/json-schema.md](./docs/json-schema.md)
6. [docs/runtime-contract.md](./docs/runtime-contract.md)

辅助文档：

- [docs/architecture.md](./docs/architecture.md)
- [docs/context-index.md](./docs/context-index.md)
- [docs/code-map.md](./docs/code-map.md)

## 开源协作

- License：[LICENSE](./LICENSE)
- Contributing：[CONTRIBUTING.md](./CONTRIBUTING.md)
- Third-party notices：[THIRD_PARTY_NOTICES.md](./THIRD_PARTY_NOTICES.md)
- Security policy：[SECURITY.md](./SECURITY.md)
- Code of conduct：[CODE_OF_CONDUCT.md](./CODE_OF_CONDUCT.md)
