# 项目全面检查报告（对照 docs/design-proposal.md 与 README 路线图）

日期：2026-11-30 ｜ 检查方式：构建 + 无头自测 + 代码逐项取证

## 检查方法

1. 全量重新构建（MSVC + Ninja）——零错误、零警告。
2. 运行 `AQUA_DIAG=1` 扫描验证：`dicts=41/41 enabled=41 words=297018`（35 MDX + 3 格式夹具 + StarDict 夹具等），`settings status=0`（INI 持久化正常）。
3. 对方案文档逐条要求做代码取证（grep 定位实现文件与行为测试）。

## 里程碑核对

| 计划项 | 状态 | 证据 | 缺口 |
|---|---|---|---|
| **M0 词典引擎** | ✅ 超出计划 | `src/dict/` 5 格式；F:\DICT 35 本 MDX + fixtures 实测加载 | 计划中的 goldendict-ng submodule 未引入（以自研解析器替代，方向不同但目标达成） |
| **M1 壳骨架** | ✅ | `Main.qml` 统一工具栏+侧栏+ArticleWeb；快捷键 Ctrl+K/B/D | 前进/后退按钮占位（无历史导航栈） |
| **M2 材质与主题** | ✅ | `GlassBar`(ShaderEffectSource+MultiEffect)、降级开关、DWM 强调色/圆角、无边框+原生缩放 | macOS vibrancy 分支未实现（计划三端，目前仅 Windows 实测） |
| **M3 词典栏·收藏·历史** | 🔶 | Chip 启停、管理页完善；收藏/历史可用 | 计划的"按天分组历史、Chip 拖拽/solo、历史持久化"未做 |
| **M4 取词弹窗与全文/翻译** | 🔶 | ScanPopup+剪贴板划词+自动隐藏；分段控件（词库/全文/翻译）已进查词框 | 全文搜索面板、翻译模式、Anki 面板、全局热键未实现 |
| **M5 设置与打磨** | 🔶 | 设置五页、持久化 INI、FoldDialog、错误提示 | i18n、a11y（VoiceOver/UIA）、快捷键可编辑、崩溃率指标未开始 |
| **M6 打包·全文·MDX** | 🔶 | windeployqt 自动部署 + dist 自包含已做；MDX 2.x 已实现 | MDD 资源、MDX 3.0、LZO、EPWING、BGL、ZIM、Xapian 全文未做 |
| 内置示例清理 | ✅ | `demoSections/usingDemo/kDemoCorpus` 全局无残留 | — |
| 空状态 | ✅ | 启动欢迎卡 / 未找到卡（居中样式） | — |

## 实测记录

- 构建：0 错误 / 0 警告；exe 590 KB + 自动部署 Qt 运行时（39 DLL + WebEngine 资源）。
- 词典库：`dicts=41 enabled=41 words=297018 folders=4 errors=0`。
- 持久化：`settings status=0`（AppData\LocalLow\GoldenDictPP\Aqua\settings.ini）。
- QML 运行期告警：0（仅退出期无害告警）。
- 代码规模：43 文件 / 5955 行。

## 缺口优先级（对照计划的后续工作）

1. **P1 历史导航与持久化**（M1/M3）：前进/后退按钮目前是占位；历史不落盘。
2. **P1 MDD 资源**：MDX 图片/发音缺失，是 F:\DICT 体验的最大短板。
3. **P2 全文搜索 + 翻译模式**（M4）：分段控件已有 UI，无后端。
4. **P2 全局热键**（M4）：`RegisterHotKey`。
5. **P3 i18n / a11y / 快捷键可编辑**（M5）。
6. **P3 EPWING / BGL / ZIM / MDX 3.0+LZO**（M0 延伸）。
7. **P3 计划偏差说明**：`gdcore` submodule 方案改为自研 `src/dict/` 格式层——体积小、可测，但 Xapian 全文与 goldendict-ng 同步能力需按原计划补齐。

## 环境与整洁度

- 发现 IDE 生成目录 `cmake-build-debug-visual-studio-2026/` 在工作区内（CLion 风格），建议删除或加入 `.gitignore`。
- `.tools/`（aqtinstall+pylib）、`.qt/`、`build/`、`dist/` 均在 `.gitignore` 中。

## 结论

M0/M1/M2 达成（其中 M0 的实现路线与原计划不同但目标完成度更高——MDX 是 F:\DICT 的主流格式）；M3/M4/M5 各完成约 60–80%，缺口集中在"计划中的打磨项"而非"方向性问题"；M6 剩余部分与上述 P1–P3 一致。当前版本功能可用、可无头回归、可自包含分发。

---

> 本文为阶段审计快照，最新计划见 [roadmap.md](../roadmap.md)。
