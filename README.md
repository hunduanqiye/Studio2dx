# Qt 版 cocos2d-x 编辑器

## 项目简介

这是一个基于 Qt 的 cocos2d-x UI 编辑器项目，目标是提供静态 UI 页面编辑、资源组织、属性编辑、JSON 导出以及运行时还原能力。

当前仓库已经从规格整理进入早期实现阶段，已具备 Qt6/CMake 应用骨架、项目与 UI 文件管理、节点树/属性面板/画布基础联动、基础控件创建、Canvas 可视化、拖拽移动，以及部分属性的撤销/重做。

## 当前范围

本项目当前以 [requirements.md](./requirements.md) 中的 `P0` 和 `MVP` 为主，不提前承诺以下内容：

- 动画系统
- 插件系统
- 团队协作能力
- 粒子系统完整编辑能力
- 二期高级运行时能力

当前优先目标是先打通以下闭环：

- 项目与 UI 文件管理
- 画布、节点树、属性面板联动
- 基础控件编辑
- 动画时间轴剪辑、关键帧、曲线、事件轨道和画布帧预览
- 预制体保存和插入
- 组件模板创建、列表显示和插入
- 复用节点片段保存和插入
- 模板实例来源记录和同步
- 自定义控件注册和新增节点入口
- 节点脚本绑定占位
- 节点运行时动态数据注入
- 团队共享模板导出
- 资源面板锁文件切换
- 当前文档与已保存 JSON 变更对比
- 插件清单、自定义导出器配置和自定义面板入口
- 工作区构建脚本入口
- `package.ps1` 打包入口
- 发布前项目、文档、脚本、构建和资源检查
- 资源缺失、绝对路径和锁文件规范检查
- 自定义 JSON 导出
- cocos2d-x 运行时 `loadFromJson(path)` 还原

## 核心文档

- [功能清单](./requirements.md)
- [编辑器架构草案](./docs/architecture.md)
- [控件规格草案](./docs/control-spec.md)
- [项目格式草案](./docs/project-format.md)
- [交互规则草案](./docs/interaction-spec.md)
- [JSON 数据结构草案](./docs/json-schema.md)
- [运行时接入契约草案](./docs/runtime-contract.md)

## 支持的首批控件

首轮文档和实现默认围绕以下控件展开：

- `Node`
- `Sprite`
- `ImageView`
- `Button`
- `Label`
- `Layout`
- `ScrollView`（增强项）
- `ListView`（增强项）
- `PageView`（增强项）
- `LoadingBar`（增强项）
- `Slider`（增强项）
- `CheckBox`（增强项）
- `TextField`（增强项）
- `RichText`（增强项）
- `ParticleSystem`（增强项）

二期动画目前已实现时间轴剪辑、关键帧记录、曲线编辑、事件轨道和画布帧预览，组件化能力已支持预制体、组件模板、复用节点片段和模板实例同步的本地复用，高级接入已支持自定义控件注册；尚未实现运行时播放闭环。

## 开发主线

根据 `requirements.md`，建议开发顺序保持为：

1. 项目管理、文件管理、JSON 数据模型
2. 画布面板、节点树面板、属性面板
3. 基础控件支持
4. 资源浏览、拖拽、替换
5. 吸附、对齐、撤销重做
6. 静态预览、JSON 导出、运行时加载闭环

## 当前运行方式

当前仓库已经带了最小 Qt6/CMake 启动骨架，可直接用根目录脚本：

```powershell
.\build.ps1
.\run.ps1
.\package.ps1
```

默认脚本使用本机 Qt 路径：

- `D:/Qt/6.9.2/mingw_64`

如果你的 Qt 安装路径不同，可临时覆盖：

```powershell
.\build.ps1 -QtRoot 'D:/Qt/6.9.2/mingw_64'
.\run.ps1 -QtRoot 'D:/Qt/6.9.2/mingw_64'
```

也可以设置环境变量后长期复用：

```powershell
$env:COCOSEDITOR_QT_ROOT = 'D:/Qt/6.9.2/mingw_64'
```

说明：

- 当前脚本默认按 `MinGW + Ninja` 路径布局自动补齐工具链
- 如果你后续改用 `MSVC` 套件，建议在 Visual Studio Developer PowerShell 中运行，并按实际生成器参数单独调整

## 当前缺口

以下内容仍需后续继续补齐：

- 资源浏览、资源拖拽与资源缺失提示
- zOrder、customData、更多控件专有字段编辑
- 多选、框选、对齐、吸附
- 独立导出流程
- `loadFromJson(path)` 运行时加载闭环

## 里程碑定义

### P0

- 能做出一个静态 UI 页面
- 能保存并再次打开不乱
- 能导出到 cocos2d-x 项目
- 游戏里能正确加载并显示

### MVP

- 具备完整工作区
- 支持基础控件与常用属性
- 支持资源管理、对齐布局、预览和导出

## 文档使用方式

- 先看 [requirements.md](./requirements.md) 对齐需求边界
- 再看 [docs/project-format.md](./docs/project-format.md) 定义项目目录和路径规则
- 再看 [docs/control-spec.md](./docs/control-spec.md) 对齐基础控件语义
- 再看 [docs/interaction-spec.md](./docs/interaction-spec.md) 对齐编辑器交互规则
- 再看 [docs/json-schema.md](./docs/json-schema.md) 定义导入导出数据
- 最后看 [docs/runtime-contract.md](./docs/runtime-contract.md) 定义运行时加载行为

这几份文档应保持范围、交互规则、字段命名和错误策略一致。
## Runtime Preview (cocos2d-x Host)

- `Static Preview` stays in Qt and is used for editor-side visual checking.
- `Quick Run Preview (F5)` exports a temporary JSON snapshot and launches `CocosRuntimePreview` to validate runtime behavior through `loadFromJson(path)`.

### Engine Source

- cocos2d-x source is tracked as a submodule:
- path: `third_party/cocos2d-x`
- repo: `https://github.com/hunduanqiye/colts`
- branch: `master`

### Build Notes

- `build.ps1` / `run.ps1` now support dual mode:
- `-Mode Auto` (default): prefer `MSVC` preset when `VsDevCmd` is available (supports `F5` runtime preview), otherwise fallback to `MinGW`.
- `-Mode Mingw`: keep legacy MinGW + Ninja editor-only workflow.
- `-Mode Msvc -Preset x64-debug`: build and run from CMake preset output (`out/build/x64-debug`), including `CocosRuntimePreview`.

推荐在本仓库当前环境下使用以下构建命令（已验证可生成 `CocosEditor` 和 `CocosRuntimePreview`）：

```powershell
.\build.ps1 -Mode Msvc -QtRoot "D:/Qt/6.9.2/msvc2022_64"
```

说明：默认 `QtRoot` 是 `mingw_64`，若自动切到 `Msvc` 模式会出现工具链混用；显式指定 `-Mode Msvc` 和 MSVC 版 Qt 路径更稳定。

Quick start (one-click with F5 runtime preview support):

```powershell
.\run.ps1 -Mode Auto -QtRoot 'D:/Qt/6.9.2/msvc2022_64'
```

Equivalent explicit MSVC build:

```powershell
git submodule update --init --recursive
cmd /c "call ""D:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat"" -arch=x64 && cmake --preset x64-debug && cmake --build --preset x64-debug --target CocosRuntimePreview"
```
