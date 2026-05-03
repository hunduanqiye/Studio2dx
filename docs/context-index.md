# Context Index

Use this file first to decide which detailed document to read. It is an index, not a replacement for the source documents.

## Current Goal

Build a Qt-based cocos2d-x UI/scene editor for static node-tree authoring, JSON export, and runtime restoration through `loadFromJson(path)`.

## Active Scope

First-wave controls:

- `Node`
- `Sprite`
- `ImageView`
- `Button`
- `Label`
- `Layout`

Enhanced controls currently implemented:

- `ScrollView`
- `ListView`
- `PageView`
- `LoadingBar`
- `Slider`
- `CheckBox`
- `TextField`
- `RichText`
- `ParticleSystem`

Second-phase items currently implemented:

- Animation timeline editing
- Keyframe animation data editing
- Keyframe curve editing
- Animation event track editing
- Canvas animation frame preview
- Runtime animation player API (explicit play/pause/seek; `loadFromJson(path)` remains static)
- Prefab save, insert, and sync
- Prefab asset standalone open/save and animation editing

Workspace tooling entries currently available:

- Build script entry opens the workspace `build.ps1`
- Package entry opens `package.ps1`
- Release check reports project/document/script/build/resource readiness
- Resource spec check reports missing references, absolute paths, and lock files

Out of scope unless explicitly requested:

- animation runtime extensions beyond current keyframe/event playback API
- plugin system
- team collaboration
- custom control registration

## Document Routing

- Need product priority, P0/MVP boundaries, or whether a feature belongs now: read [requirements.md](../requirements.md).
- Need project creation/opening, `.cocoseditor/project.json`, `resourceRoot`, `uiRoot`, or relative path rules: read [project-format.md](./project-format.md).
- Need module responsibilities, ownership boundaries, or data flow: read [architecture.md](./architecture.md).
- Need fields, defaults, editor semantics, or limits for a control type: read [control-spec.md](./control-spec.md).
- Need canvas, hierarchy, inspector, selection, drag/drop, shortcut, undo, or alignment behavior: read [interaction-spec.md](./interaction-spec.md).
- Need editor JSON field names, import/export rules, default values, unknown field handling, or examples: read [json-schema.md](./json-schema.md).
- Need `loadFromJson(path)`, cocos2d-x type mapping, resource lookup, missing resource handling, or runtime error behavior: read [runtime-contract.md](./runtime-contract.md).

## Conflict Rules

- Product scope follows `requirements.md`.
- Editor behavior follows `interaction-spec.md`.
- Control semantics follow `control-spec.md`.
- Data shape follows `json-schema.md`.
- Runtime loading behavior follows `runtime-contract.md`.

## High-Value Invariants

- `formatVersion` is `1`.
- Node fields stay flat on the node object.
- Editor JSON must not contain absolute resource paths.
- Resource paths are stored relative to `resourceRoot`.
- Unknown fields should be preserved when possible.
- Unknown control types should be retained and marked abnormal.
- All document mutations should go through the command layer.
- Selection state is shared by canvas, hierarchy, and inspector.
- Runtime loading must tolerate missing resources.
- `Label` maps to `cocos2d::ui::Text` in v1.
- `loadFromJson(path)` stays a single-argument API.

## Common Task Shortcuts

- Project config loading/saving: `project-format.md`, then `code-map.md`.
- Editor JSON import/export: `json-schema.md`, then `runtime-contract.md` if runtime compatibility is affected.
- New or changed control property: `control-spec.md`, `json-schema.md`, and `runtime-contract.md` if exported/runtime-visible.
- Canvas, hierarchy, inspector behavior: `interaction-spec.md`, then `architecture.md` if module boundaries are affected.
- Undo/redo behavior: `interaction-spec.md`, then `architecture.md`.
- Runtime loader changes: `runtime-contract.md`, then `json-schema.md`.
- UI/main-window implementation location: `code-map.md` (Application Shell and Large File Guidance sections).
- Scope questions: `requirements.md` only unless implementation details are required.
