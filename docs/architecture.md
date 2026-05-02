# 编辑器架构草案

## 目标

本文档定义 Qt 版 cocos2d-x 编辑器的首版架构拆分，用于指导 `P0` 和 `MVP` 阶段的工程落地。

当前目标是支撑以下闭环：

- 打开项目与 UI/场景文档
- 编辑节点树、基础节点与基础控件
- 在画布、节点树、属性面板之间联动
- 导出 JSON
- 运行时通过 `loadFromJson(path)` 还原 UI/场景节点树

本文档只覆盖编辑器主干模块，不定义二期动画系统、插件系统和协作能力。

## 设计原则

- 以文档模型为中心，所有编辑操作都作用于统一的数据模型
- UI 面板不直接互相修改状态，通过控制层和文档模型同步
- 渲染预览与导出共享同一份节点数据，避免两套逻辑分叉
- 先保证静态 UI/场景节点树闭环，再逐步补强资源、对齐、撤销重做
- 模块之间优先通过明确的数据接口协作，避免跨模块直接读写内部状态

## 总体结构

首版编辑器建议拆成以下 8 个核心模块：

1. `ProjectModule`
2. `DocumentModule`
3. `CanvasModule`
4. `HierarchyModule`
5. `InspectorModule`
6. `AssetModule`
7. `CommandModule`
8. `ExportModule`

另有一个运行时对接模块：

9. `RuntimeBridge`

## 模块职责

### `ProjectModule`

负责项目级状态和工作目录管理：

- 打开项目
- 记录资源根目录
- 记录导出目录
- 管理最近项目
- 提供项目级配置读写入口

对外输出：

- 当前项目根路径
- 当前资源根目录
- 当前导出目录
- 当前打开的 UI/场景文档集合

约束：

- 不直接管理节点树内容
- 不直接负责 JSON 解析细节

### `DocumentModule`

这是编辑器的核心模块，负责 UI/场景文档数据本体：

- 加载编辑器 JSON
- 保存编辑器 JSON
- 持有当前文档的根节点树
- 持有设计分辨率
- 提供节点增删改查接口
- 维护选中节点集合
- 维护脏状态

建议内部对象：

- `ProjectState`
- `DocumentState`
- `NodeModel`
- `SelectionState`

`DocumentModule` 应作为以下模块的共同数据源：

- `CanvasModule`
- `HierarchyModule`
- `InspectorModule`
- `ExportModule`

### `CanvasModule`

负责画布显示与直接编辑体验：

- 显示当前文档节点树
- 节点选中高亮
- 锚点显示
- 拖拽移动
- 框选
- 画布缩放
- 画布平移
- 网格与对齐辅助显示

输入：

- `DocumentModule` 提供的节点树和选中状态

输出：

- 用户在画布上的选中变更
- 节点位置和尺寸修改命令

约束：

- 不直接改写节点数据
- 所有变更应通过 `CommandModule` 或 `DocumentModule` 的统一接口提交

### `HierarchyModule`

负责节点树面板：

- 展示层级结构
- 节点选中联动
- 新增节点
- 删除节点
- 重命名节点
- 拖拽调整父子层级
- 搜索节点

输入：

- `DocumentModule` 的节点树结构
- 当前选中状态

输出：

- 节点结构变更命令
- 节点选中变更

### `InspectorModule`

负责属性面板编辑：

- 展示当前选中节点的通用属性
- 展示控件专有属性
- 编辑位置、尺寸、锚点、缩放、旋转
- 编辑资源、文本、字体、九宫格等字段
- 支持多选场景下的公共属性编辑

输入：

- 当前选中节点
- 节点类型定义
- `json-schema.md` 中的字段规格

输出：

- 属性修改命令

约束：

- 字段名必须与 [json-schema.md](./json-schema.md) 保持一致
- 不在面板层重新发明独立数据结构

### `AssetModule`

负责资源目录与资源引用工作流：

- 浏览资源目录
- 搜索资源
- 生成缩略图或预览信息
- 拖拽资源到画布或属性面板
- 检测资源缺失
- 提供路径修复辅助

输入：

- `ProjectModule` 的资源根目录

输出：

- 标准化资源路径
- 资源替换命令
- 资源缺失诊断结果

约束：

- 输出给文档模型的路径必须始终是相对资源根目录的相对路径

### `CommandModule`

负责编辑命令和可撤销操作：

- 封装节点新增、删除、移动、重命名、改属性等操作
- 维护撤销栈
- 维护重做栈
- 保证跨面板操作的一致性

首版建议所有会改动文档的入口都走命令层，包括：

- 画布拖拽
- 节点树结构调整
- 属性面板改值
- 资源替换

这样后续接入撤销重做时不会返工。

### `ExportModule`

负责把内存中的文档模型导出为规范 JSON：

- 从 `DocumentModule` 读取文档状态
- 按 [json-schema.md](./json-schema.md) 输出顶层结构
- 输出完整节点树
- 导出通用字段和控件专有字段
- 导出前执行最小校验

约束：

- 导出的字段集合、命名和默认值策略必须与 `json-schema.md` 一致
- 不直接依赖画布显示状态

### `RuntimeBridge`

负责编辑器与运行时契约的衔接，不直接承担运行时实现：

- 组织导出后的 JSON 交给 cocos2d-x 运行时
- 对齐 [runtime-contract.md](./runtime-contract.md) 中的字段和类型命名
- 为调试提供最小页面加载入口

首版可只做到：

- 导出 JSON
- 调用或模拟调用 `loadFromJson(path)` 所需输入条件

## 数据流

首版主数据流固定为：

1. `ProjectModule` 打开项目并确定资源根目录
2. `DocumentModule` 新建或加载 UI/场景文档
3. `CanvasModule`、`HierarchyModule`、`InspectorModule` 从 `DocumentModule` 读取状态并显示
4. 用户操作由各面板转换成命令，提交给 `CommandModule`
5. `CommandModule` 调用 `DocumentModule` 修改文档模型
6. `DocumentModule` 广播文档变更，驱动画布和面板刷新
7. `ExportModule` 从 `DocumentModule` 读取状态并导出 JSON
8. `RuntimeBridge` 使用导出结果对接运行时加载

关键约束：

- 只有 `DocumentModule` 持有“真实文档状态”
- 面板显示状态可以各自缓存，但不能成为最终数据源

## 关键对象建议

首版建议至少有以下核心对象：

### `ProjectState`

- `projectRootPath`
- `resourceRootPath`
- `exportRootPath`
- `recentFiles`

### `DocumentState`

- `formatVersion`
- `designResolution`
- `rootNode`
- `isDirty`
- `currentFilePath`

### `NodeModel`

- 通用字段与控件专有字段
- `children`
- 原始未知字段透传区

### `SelectionState`

- 当前选中节点 ID 列表
- 主选中节点 ID

### `Command`

- `execute()`
- `undo()`
- `redo()`

## 分层边界

建议至少分为以下三层：

### 表现层

- Qt 窗口、面板、工具栏、菜单
- 只负责展示和收集用户输入

### 控制层

- 面板控制器
- 选择同步
- 命令分发

### 数据层

- 项目状态
- 文档模型
- 导入导出
- 资源索引

边界规则：

- 表现层不直接操作 JSON 文件
- 数据层不依赖具体 Qt 控件
- 控制层负责把 UI 事件翻译成文档操作

## 首版开发顺序映射

结合 `requirements.md`，建议按以下顺序实现：

1. `ProjectModule` + `DocumentModule`
2. `HierarchyModule` + `InspectorModule` 的最小可用版本
3. `CanvasModule` 的节点显示、选中和拖拽
4. 6 个基础控件的数据模型与属性编辑
5. `AssetModule` 的资源浏览和替换
6. `CommandModule` 的撤销重做主链路
7. `ExportModule` + `RuntimeBridge`

## 首版刻意不做

- 粒子系统完整编辑
- 动画时间轴
- 插件系统
- 协作能力
- 自定义控件注册
- 动态数据注入
- 复杂布局系统

这些能力不应反向污染首版模块边界。

## 验收标准

架构层面至少要满足以下结果：

- 任一面板修改节点后，节点树、画布、属性面板能同步刷新
- 导出的 JSON 与 [json-schema.md](./json-schema.md) 一致
- 运行时加载约定与 [runtime-contract.md](./runtime-contract.md) 一致
- 新增控件类型时，只需要扩展节点模型、属性面板和导出映射，不需要重写面板通信方式
- 接入撤销重做时，不需要把各面板的改值逻辑全部返工

## 待补问题

- 画布预览是直接使用 Qt 图元渲染，还是嵌入 cocos2d-x 预览容器
- `DocumentModule` 是否同时承担导入校验，还是拆出单独解析器
- 资源缩略图缓存是否在首版就单独成模块
- 多文档切换时，选中状态和撤销栈的隔离方式
