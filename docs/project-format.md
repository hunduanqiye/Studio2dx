# 项目格式草案

## 目标

本文档定义 Qt 版 cocos2d-x 编辑器首版的项目目录结构、项目配置文件、UI/场景文档组织方式以及资源和导出路径规则。

本文档用于统一以下问题：

- 一个“项目”在磁盘上如何组织
- 项目配置保存在哪里
- UI/场景文档放在哪里
- 资源根目录和导出目录如何配置
- 文档中的相对路径以什么为基准

本文档与 [json-schema.md](./json-schema.md)、[runtime-contract.md](./runtime-contract.md) 和 [architecture.md](./architecture.md) 配套使用。

## 核心约定

- 一个项目对应一个项目根目录
- 一个项目对应一个资源根目录
- 一个项目包含多个 UI/场景文档
- 打开项目后，用户才能新建、打开和保存 UI/场景文档
- UI/场景文档内容使用编辑器定义的 JSON 结构
- 所有资源引用路径都相对资源根目录保存

## 推荐目录结构

首版推荐使用以下目录结构：

```text
MyGameUIProject/
  .cocoseditor/
    project.json
    custom_controls.json
    shared_templates/
    plugins/
      plugins.json
    exporters/
      custom_exporter.json
    templates/
      ConfirmDialog.prefab.json
  export/
  res/
    scenes/
      main.scene.json
    ui/
      home.ui.json
      common/
        dialog_confirm.ui.json
```

各目录职责：

- `.cocoseditor/`
  - 编辑器私有配置目录
- `.cocoseditor/project.json`
  - 当前项目的项目配置文件
- `.cocoseditor/custom_controls.json`
  - 当前项目已注册的自定义控件类型列表
- `.cocoseditor/shared_templates/`
  - 团队共享模板导出目录
- `.cocoseditor/plugins/`
  - 插件目录和插件清单
- `.cocoseditor/exporters/`
  - 自定义导出器配置目录
- `.cocoseditor/templates/`
  - 预制体和组件模板目录
- `export/`
  - 默认导出目录
- `res/`
  - 默认资源根目录，允许放置 `*.scene.json`、`*.ui.json` 和其他素材文件

说明：

- `export/` 和 `res/` 是默认推荐目录，不是强制固定目录名
- 资源根目录和导出目录都允许在项目配置中重新指定
- 自定义控件注册、插件系统和自定义导出器目前为占位能力；相关文件/目录可由对应入口创建。

## 模板文件

`.cocoseditor/templates/` 当前保存两类可复用文件：

- `*.prefab.json`：从当前文档中选中的节点保存，保留节点的完整层级和属性。主流程为从 `Hierarchy` 拖拽节点到 `Project` 面板目标目录生成文件。
- `*.component.json`：旧版组件模板兼容文件，首版仅用于读取和迁移。
- `*.fragment.json`：旧版节点片段兼容文件，首版仅用于读取和迁移。

Prefab 文件结构：

```json
{
  "formatVersion": 1,
  "type": "Prefab",
  "name": "ButtonPrefab",
  "animations": [],
  "rootNode": {}
}
```

字段说明：

- `formatVersion` 固定为 `1`
- `type` 固定为 `Prefab`
- `name` 为模板显示名称
- `rootNode` 为符合编辑器 JSON 节点结构的根节点对象
- `animations` 为 prefab 自带动画数据，结构与文档级 `animations` 一致

插入 prefab 时，编辑器读取 `rootNode` 并通过命令层插入到目标层级位置。`Insert Prefab` 按钮入口默认插到当前选中节点下；`Project -> Hierarchy` 拖拽入口按落点决定父子/同级位置。插入后的根节点会在 `customData.templateInstance` 中记录 prefab 来源：

```json
{
  "sourcePath": ".cocoseditor/templates/ButtonPrefab.prefab.json",
  "templateType": "Prefab",
  "nodeIndex": 0
}
```

Prefab 实例同步会根据 `sourcePath` 重新读取 prefab 文件，并用对应节点内容更新实例。同步时保留实例当前 `transform`，并保留 `customData.templateInstance` 绑定信息。Prefab 自带 `animations` 只属于 prefab 资产本身，不自动并入宿主文档。

## Prefab 资产独立编辑

编辑器支持把 `*.prefab.json` 作为与 Scene/UI 文档并列的资产类型直接打开和保存。进入 prefab 编辑模式后：

- 画布、层级、检查器和动画面板都绑定到该 prefab 的 `rootNode` 与 `animations`
- 动画编辑直接读写 prefab 文件自身的 `animations`
- 保存 prefab 时不做 scene 到 prefab 的节点 ID 重映射
- 在 Scene 中执行 `Hierarchy -> Project` 拖拽保存、`Insert Prefab`、`Project -> Hierarchy` 拖拽插入、`Sync Prefab` 的语义保持不变
- `Project -> Hierarchy` 拖拽插入仅接受 `*.prefab.json`
- `Sync Prefab` 仅同步实例节点树和 prefab 绑定信息，不会把 prefab 动画复制进宿主 Scene/UI 文档

兼容性：

- 旧 `*.component.json` / `*.fragment.json` 仍可打开
- 打开后按 prefab 资产语义加载为 `rootNode` + `animations`，用于迁移到 `*.prefab.json`

## 自定义控件注册

当前自定义控件注册仍为占位能力。项目打开时若执行注册动作，会写入：

```text
.cocoseditor/custom_controls.json
```

文件结构：

```json
{
  "formatVersion": 1,
  "customControls": [
    {
      "type": "MyWidget"
    }
  ]
}
```

编辑器将注册类型加入新增节点列表，并按未知控件兼容规则保存节点。自定义控件节点的 `type` 使用注册名，`customData.customControl` 为 `true`。

## 团队共享模板

团队共享模板导出到：

```text
.cocoseditor/shared_templates/
```

文件结构：

```json
{
  "formatVersion": 1,
  "type": "TeamSharedTemplate",
  "name": "ConfirmDialog",
  "exportedAt": "2026-04-27T00:00:00Z",
  "rootNode": {}
}
```

该文件用于提交到团队共享目录或版本库，`rootNode` 保存选中节点的完整节点结构。这个导出能力已经有最小实现，但仍属于工具型能力，不等同于协作平台闭环。

## 资源锁定

资源面板的锁定操作会在资源文件旁写入同名锁文件：

```text
res/ui/button/start.png.lock
```

再次执行锁定操作会删除该锁文件。锁文件内容为 UTC ISO 时间戳，用于团队流程或外部工具识别该资源当前被锁定。

## 工具扩展配置

插件系统当前为占位能力，会创建并打开配置：

```text
.cocoseditor/plugins/plugins.json
```

首版清单结构：

```json
{
  "formatVersion": 1,
  "plugins": []
}
```

自定义导出器当前为占位能力，会创建配置：

```text
.cocoseditor/exporters/custom_exporter.json
```

自定义面板扩展当前为占位能力：创建一个可停靠面板并加入视图菜单，供后续扩展内容挂载。

## 项目配置文件

项目配置文件固定路径：

```text
.cocoseditor/project.json
```

首版建议结构如下：

```json
{
  "projectVersion": 1,
  "projectName": "MyGameUIProject",
  "resourceRoot": "res",
  "uiRoot": "res",
  "exportRoot": "export"
}
```

### 字段说明

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `projectVersion` | `number` | 是 | `1` | 项目格式版本号 |
| `projectName` | `string` | 是 | 目录名 | 项目显示名称 |
| `resourceRoot` | `string` | 是 | `res` | 相对项目根目录的资源根目录 |
| `uiRoot` | `string` | 是 | `res` | 相对项目根目录的 UI 默认目录（兼容字段） |
| `exportRoot` | `string` | 是 | `export` | 相对项目根目录的导出根目录 |

### 路径规则

- `resourceRoot`、`uiRoot`、`exportRoot` 首版统一保存为相对项目根目录的相对路径
- 首版不在项目配置中保存绝对路径
- 打开项目时，编辑器需要先解析项目根目录，再拼出这三个目录的绝对路径

## UI/场景文档规则

### 文件扩展名

首版推荐场景文档扩展名为：

```text
*.scene.json
```

历史 UI 文档扩展名继续兼容：

```text
*.ui.json
```

说明：

- 文件内容仍然是标准 JSON
- `*.scene.json` 用于新的 UI/场景节点树文档
- `*.ui.json` 作为兼容扩展名继续支持，用于已有 UI 工程和运行时包

### 存放位置

- 推荐将 UI/场景文档存放在 `res/` 或其子目录
- 允许在项目根目录内的任意子目录存放 UI/场景文档
- 不允许把 UI/场景文档保存到项目根目录之外

### 导入规则

- 导入 JSON 文件表示导入当前编辑器格式的 UI/场景文档
- 若导入文件已符合当前 schema，可直接复制或保存到项目根目录内任意子目录
- 若导入文件来自项目外部，保存后必须进入当前项目目录管理

### 打开规则

- 只有在成功打开项目后，才能打开具体 UI/场景文档
- 最近打开的 UI/场景文档记录应与所属项目绑定

## 资源根目录规则

### 资源目录

- `resourceRoot` 是当前项目内所有资源路径的基准目录
- `Project` 面板浏览当前项目根目录，允许用户在同一面板查看 UI/场景文档和资源文件
- 资源拖拽、资源替换和资源预览都基于 `resourceRoot`

### 资源路径存储

- 节点中的 `resource`、`normalResource`、`backgroundResource` 等字段，统一保存为相对 `resourceRoot` 的相对路径
- 路径分隔符在导出和保存时统一使用 `/`
- 不在编辑器 JSON 中保存资源绝对路径

示例：

- 正确：`ui/button/start_normal.png`
- 错误：`E:\Projects\Game\res\ui\button\start_normal.png`

### 资源缺失

- 若项目配置中的 `resourceRoot` 不存在，项目仍可打开；`Project` 面板仍可浏览项目文件，但资源拖拽、资源替换和资源检查功能进入异常状态
- 若 UI 中引用的资源不存在，应由资源检查和运行时容错处理，不修改原路径
- 一键导出 cocos2d-x 可用包时，若检测到资源绝对路径、越出 `resourceRoot` 的相对路径或缺失资源文件，应阻止导出并提示问题列表

## 导出目录规则

### 导出目录

- `exportRoot` 是当前项目的默认导出根目录
- 一键导出全部 UI cocos2d-x 可用包时，默认选择 `exportRoot` 作为输出目录
- 输出目录允许为空目录；若目录非空，导出前可清空后再生成新包

### 导出内容

一键导出输出一个可直接复制到 cocos2d-x `Resources/` 的目录包，包含：

- `uiRoot` 下所有 `*.scene.json` 与 `*.ui.json` 文件
- UI/场景文档引用到的资源文件（图片、字体、粒子等）
- 导出结果日志或错误信息

路径规则：

- 每个编辑器 JSON 若位于 `resourceRoot` 内，导出后保持相对 `resourceRoot` 的路径
- 每个编辑器 JSON 若不在 `resourceRoot` 内，导出到 `scenes/<文件名>`
- 资源文件按其相对 `resourceRoot` 的路径复制到导出包
- 导出包内路径可直接用于 `loadFromJson(path)`，例如 `loadFromJson("scenes/main.scene.json")` 或兼容旧 UI 文档的 `loadFromJson("ui/home.ui.json")`

## 项目生命周期

### 新建项目

新建项目时默认创建：

- `.cocoseditor/`
- `.cocoseditor/project.json`
- `export/`
- `res/`
- `res/scenes/`（默认场景示例文件目录）
- `res/ui/`（兼容 UI 示例文件目录）

默认值建议：

- `projectVersion = 1`
- `projectName = 项目目录名`
- `resourceRoot = "res"`
- `uiRoot = "res"`
- `exportRoot = "export"`

### 打开项目

打开项目时应执行以下校验：

1. 项目根目录存在
2. `.cocoseditor/project.json` 存在
3. `project.json` 结构可解析
4. `projectVersion` 受支持
5. `uiRoot` 可解析
6. `resourceRoot` 和 `exportRoot` 可解析

说明：

- `uiRoot` 缺失时给出告警但仍可打开项目（兼容旧项目）
- `resourceRoot` 缺失时可继续打开项目，但资源功能进入异常状态
- `exportRoot` 缺失时可在首次导出时自动创建

### 保存项目设置

- 修改资源根目录、UI 根目录或导出目录时，应写回 `.cocoseditor/project.json`
- 路径写回前应标准化为相对项目根目录的相对路径

## 与其他文档的关系

- `requirements.md`
  - 定义“一个项目对应一个资源根目录、一个项目包含多个 UI/场景文档”的产品边界
- `json-schema.md`
  - 定义 UI/场景文档内部 JSON 的字段结构
- `runtime-contract.md`
  - 约束运行时如何基于资源根目录解析资源路径
- `interaction-spec.md`
  - 约束打开项目、资源拖拽和保存 UI 时的交互行为

## 首版限制

- 首版不支持一个项目绑定多个资源根目录
- 首版不支持把 UI/场景文档保存到项目外部
- 首版不支持在项目配置中保存绝对路径
- 首版不支持导出后自动修改运行时宿主的搜索路径配置

## 验收标准

- 新建项目后，磁盘目录结构符合本文档定义
- 打开项目后，编辑器能正确解析 `project.json`
- 新建和保存 UI/场景文档时，文件被保存到项目根目录内
- 编辑器 JSON 中的资源引用路径始终相对 `resourceRoot`
- 修改资源根目录或导出目录后，配置文件能正确持久化

## 待补问题

- 是否需要在项目配置中加入最近打开文档列表
- 是否需要支持项目模板元数据
