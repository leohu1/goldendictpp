# GoldenDict++ 「Aqua」现代化界面实现方案

> 目标：以 [xiaoyifang/goldendict-ng](https://github.com/xiaoyifang/goldendict-ng) 的功能为基线，重新设计一套 **比 goldendict-ng 更现代、遵循 Apple 设计语言（HIG）** 的桌面界面，并给出可落地的工程实现路径。
>
> 配套交付物：[交互式界面原型 `mockup/index.html`](../mockup/index.html)（浏览器可直接打开、可切换深浅色 / 折叠侧栏 / 切换词典），以及渲染图 [`mockup/screenshot-light.png`](../mockup/screenshot-light.png)、[`mockup/screenshot-dark.png`](../mockup/screenshot-dark.png)。

---

## 1. 现状分析：goldendict-ng 的界面盘点

goldendict-ng 保留了 2008 年版 GoldenDict 的整体骨架：`QMainWindow` + `QToolBar` + `QDockWidget` + `QTreeView` + `QTextBrowser/QtWebEngine`。它的现代化工作集中在**内核**（Qt6、WebEngine、Xapian 全文检索、>10M 词头、HiDPI、暗色主题、Anki、`goldendict://` scheme），而**外壳（UI）基本没动**。

| 区域 | goldendict-ng 现状 | 主要问题 |
|---|---|---|
| 顶部工具栏 | 多行 `QToolBar`，可拖拽、可溢出到「>>」 | 视觉密度高但层次平；图标是 Tango 风格（2005 年 GNOME 图标集），社区也反馈"偏古早"[^1] |
| 查词输入框 | 工具栏内嵌 `QLineEdit`，长度固定 | 长句/翻译模式被遮挡；字号跟随图标尺寸，缩放时易失调[^1] |
| 词典栏（Dict Bar） | 单行图标条，超出需点右侧按钮展开 | 词典多时只能看到一部分，开关词典要反复点开[^1] |
| 左侧面板 | `QDockWidget`（收藏 / 历史 / 词典源树） | Dock 可被拖散、标题栏冗余；树形控件是原生 Win32 观感 |
| 文章视图 | WebEngine 单页堆叠所有词典结果 | 缺少结果级导航（无 TOC、无"跳到下一本词典"的视觉提示）；样式依赖用户 CSS |
| 主题 | 跟随 Fusion/Palette 的暗色 | 只有"换色"，没有材质、层次、动效；圆角与间距不统一 |
| 设置 | 传统多 Tab `QDialog` | 与当代（macOS System Settings / Win11 Settings）体验差距最大 |

**结论**：要做到"比 goldendict-ng 更现代"，改动必须发生在**渲染层与交互层**，而不是继续调色板。QWidgets 想做出毛玻璃、连续圆角、弹性动效、层级阴影，需要大量自绘且性能差（CPU 合成、无 GPU 动画）。

[^1]: FreeMdict 论坛对 GoldenDict-ng UI 的讨论（图标集年代感、搜索框长度、Dict Bar 多行显示诉求）：https://forum.freemdict.com/t/topic/11495
[^2]: GoldenDict-ng 架构（索引 4 段、`gdlookup://` → ArticleMaker → `bres://`/`qrc://`）：https://xiaoyifang.github.io/goldendict-ng/architecture/

---

## 2. 设计目标与原则

采用 Apple HIG 的三条核心原则，并针对"词典工具"做具体化：

1. **Clarity（清晰）** — 内容优先。词头、音标、释义是主角；chrome（工具栏、侧栏）退到半透明材质之后。文本最小 11pt，正文 ≥15px，对比度 ≥4.5:1。
2. **Deference（谦抑）** — 界面为内容服务。工具栏在滚动时收敛（collapse-on-scroll）；词典栏只占一行高度；hover 才出现的操作。
3. **Depth（层次）** — 用**材质（Materials）+ 阴影层级 + 视差动效**表达空间：底层壁纸 → 半透明工具栏/侧栏（regular material）→ 内容卡片（elevated surface）→ 浮层（popover / sheet）。

产品级目标（相对 goldendict-ng 的增量）：

- 一套 **Design Token**（颜色/字体/间距/圆角/动效）驱动全部界面，深浅色与强调色**跟随系统**并可应用内覆盖。
- **统一工具栏（unified toolbar）** + **胶囊查词框** + **多行词典 Chip 栏**（解决上表两个高频抱怨）。
- **结果导航**：文章内浮动 TOC（词典目录）+ 词典卡片锚点跳转 + 阅读位置记忆。
- **取词弹窗（scan popup）** 重做成 macOS 通知卡片式浮层：材质背景、圆角 14、进场缩放+淡入、300ms 后自动跟随光标。
- **设置窗口**改成 macOS System Settings 风格：左侧分类 + 右侧表单，搜索框置顶。
- 全程 60fps GPU 合成，动效遵守 *Reduce Motion*。

---

## 3. 技术选型

### 3.1 三个候选方案对比

| 方案 | 说明 | 材质/动效 | 复用 GD 内核 | 打包体积 | 结论 |
|---|---|---|---|---|---|
| A. QWidgets + QSS 深度美化 | 现状渐进改 | ❌ 无真毛玻璃、无 GPU 动效 | ✅ 100% | 小 | 达不到目标 |
| B. **Qt Quick (QML) 外壳 + 保留 C++ 内核** | 新写 shell，内核以库形式桥接 | ✅ `ShaderEffect`/`MultiEffect`/Blur、`Behavior`/spring | ✅ 高（core 层不变） | 中（+Qt6 QML） | **推荐** |
| C. Tauri / Electron Web 前端 | 全 Web 技术 | ✅ | ⚠️ 需把内核重写为服务/FFI | 大 | 内核重写成本不可接受 |

**推荐 B**：QML 是唯一能同时满足"Apple 级视觉（材质、连续圆角、弹性动效）"和"直接复用 GoldenDict 的 C++ 词典引擎（stardict/dictzip/zim/xapian/opencc）"的路线。文章渲染继续用 **QtWebEngine**，从而 100% 兼容 mdx/mdd 的 HTML+CSS+JS 词典生态——这是 GoldenDict 的命脉，绝不能动。

### 3.2 总体架构

```
┌──────────────────────────────────────────────────────────────┐
│  Aqua Shell (新增, QML/Qt Quick)                              │
│  ┌────────────┬───────────────────────────┬────────────────┐  │
│  │ Sidebar    │  ArticleArea              │ DictBar(chips) │  │
│  │ ListModel  │  WebEngineView + overlay  │  ToggleGroup   │  │
│  └────────────┴───────────────────────────┴────────────────┘  │
│  Aqua UI Kit: Material/Blur, AquaButton, CapsuleField, ...    │
├──────────────────────────────────────────────────────────────┤
│  Bridge 层 (Qt C++, Q_INVOKABLE / property / signal)          │
│  LookupController │ DictListModel │ HistoryModel │ Favorites  │
│  GroupController  │ FullTextSearch │ Preferences │ AnkiClient│
├──────────────────────────────────────────────────────────────┤
│  GD Core（来自 goldendict-ng，基本不改）                       │
│  dict/, fileread/, html/, xapian/, lipq/hunspell, opencc,     │
│  ArticleMaker, DataRequest, gdlookup:// & bres:// scheme      │
├──────────────────────────────────────────────────────────────┤
│  Native 材质层 (可选): macOS NSVisualEffectView / Win11 acrylic│
└──────────────────────────────────────────────────────────────┘
```

要点：

- **内核零重写**：把 goldendict-ng 的 `src/dict`、`src/html` 等编成静态库 `gdcore`，QML 侧只通过 Bridge 暴露的最小 API 交互（`lookup(word)`、`toggleDict(id)`、`switchGroup(id)`）。
- **文章渲染**：`qtwebengine` 的 QML `WebEngineView` 直接加载 `gdlookup://localhost?word=…`，沿用 [官方文档描述的链路](https://xiaoyifang.github.io/goldendict-ng/architecture/)；`bres://`、`qrc://` 资源拦截保持原实现。
- **多标签**：一个 `WebEngineView` + 页面内 TOC 通常足够；标签页用 `TabController` 管理多个 profile 内的 history。
- **材质实现分层**：
  - macOS 14+：`NSVisualEffectView` 作为窗口背景（`obj-c++` 小段代码，经 `QWindow::winId()` 挂载），获得真 vibrancy；
  - Windows / Linux：`ShaderEffectSource` 抓取内容区 → `MultiEffect`(blur 30px + saturate 1.8 + 亮度补偿) 作为工具栏/侧栏背景，视觉近似 Liquid Glass；
  - 低配/远程桌面：token 开关自动降级为纯色 surface（`aqua.materials.enabled=false`）。
- **单实例 & 全局取词热键 & `goldendict://`**：沿用内核已有实现，Bridge 转发到 QML 窗口。

### 3.3 工程结构

```
goldendictpp/
├─ CMakeLists.txt            # 复用 GD-ng 的 vcpkg 依赖: qt6-webengine, xapian, hunspell, bom, lzma…
├─ src/core/                 # 从 goldendict-ng 移植（dict 引擎、ArticleMaker、xapian…）
├─ src/bridge/               # QML 可见的控制器（QObject + QML_ELEMENT）
├─ src/qml/                  # Aqua Shell
│  ├─ main.qml  MainWindow.qml
│  ├─ components/  Material.qml  CapsuleSearchField.qml  DictChipBar.qml  SidebarView.qml
│  ├─ pages/       ArticlePage.qml  FavoritesPage.qml  FullTextPage.qml  SettingsWindow.qml
│  └─ popups/      ScanPopup.qml  GroupPicker.qml  HeadwordList.qml
├─ resources/
│  ├─ icons/  *.svg (Aqua 风格单色图标, 描边 1.5pt, 24×24 网格)
│  └─ fonts/  Inter Variable, MiSans/PingFang fallback 声明
├─ theme/  tokens.json  light.tokens  dark.tokens   # 与原型共用同一套 token
├─ mockup/ index.html  screenshot-*.png             # 本方案的视觉稿（可直接给前端/设计师对齐）
└─ docs/ design-proposal.md（本文）
```

---

## 4. Design Tokens（与原型文件 `mockup/index.html` 共用）

### 4.1 颜色（语义化，深浅色成对）

| Token | Light | Dark | 用途 |
|---|---|---|---|
| `--bg-window` | `#FFFFFF` | `#1C1C1E` | 内容底 |
| `--bg-sidebar` | `rgba(246,246,247,.72)` | `rgba(38,38,42,.68)` | 侧栏（材质） |
| `--bg-toolbar` | `rgba(249,249,251,.72)` | `rgba(32,32,36,.70)` | 统一工具栏（材质） |
| `--surface-1` | `#FFFFFF` | `#2C2C2E` | 词典卡片 |
| `--surface-2` | `#F2F2F5` | `#3A3A3C` | 输入槽/次级卡片 |
| `--separator` | `rgba(60,60,67,.18)` | `rgba(255,255,255,.12)` | 1px 发丝线 |
| `--label` | `#1D1D1F` | `#F5F5F7` | 主文本 |
| `--label-2` | `rgba(60,60,67,.62)` | `rgba(235,235,245,.62)` | 次文本 |
| `--accent` | `#007AFF` | `#0A84FF` | 主操作/选中（跟随系统强调色） |
| `--green` / `--orange` / `--purple` | `#34C759` / `#FF9500` / `#AF52DE` | `#30D158` / `#FF9F0A` / `#BF5AF2` | 词典分类点 |
| `--fill-hover` / `--fill-active` | `rgba(120,120,128,.10)` / `.20` | `rgba(120,120,128,.22)` / `.34` | 控件按下态 |

阴影层级（Light / Dark）：`card` `0 1px 2px rgba(0,0,0,.06), 0 8px 24px rgba(0,0,0,.06)`；`popover` `0 12px 40px rgba(0,0,0,.18)`；暗色下改用 1px 内描边替代外阴影以保证边界可读。

### 4.2 字体与排版

| 角色 | 规格 | macOS 回退链 | Windows/Linux 回退链 |
|---|---|---|---|
| 词头 Headword | 28px / 700 / -0.02em | SF Pro Display | Inter Variable, Segoe UI Variable Display |
| 标题 Title | 17px / 600 | SF Pro Text | Inter, Segoe UI Variable Text |
| 正文 Body | 15px / 400 / 行高 1.65 | PingFang SC + SF Pro | MiSans / HarmonyOS Sans SC, Noto Sans CJK |
| 说明 Caption | 12px / 400 / `--label-2` | 同上 | 同上 |
| 音标 IPA | 15px / `SF Mono`, Menlo, Cascadia Code | — | — |

> 授权提示：**SF Pro / SF Symbols 的许可证只允许在 Apple 平台使用**。跨平台方案 = macOS 用系统字体与真 SF Symbols；其他平台用 **Inter + MiSans（均可免费商用）** 与按 SF Symbols 视觉规范自绘/重描边的图标集（24×24 网格、1.5pt 描边、圆角端点）。CJK 由 PingFang → MiSans/Noto 兜底，保证中文词典排版不发虚。

### 4.3 形状、间距、动效

- 圆角：窗口 12、卡片 10、控件 8、Chip/搜索框 = 全圆（capsule）。使用 **continuous corner**（超椭圆）近似：QML 侧用自定义 `Shape` 路径或 9-patch 贴图，Web 原型用 `border-radius` + `corner-shape` 渐进增强。
- 间距：4pt 基线网格（4/8/12/16/20/24）。
- 动效 token：`ease-out 180ms`（hover）、`spring(damping 0.8, response 0.28)`（侧栏折叠、卡片出现）、`200ms ease`（页面切换）；列表进场做 12px 位移 + 淡入，`stagger 30ms`。所有动效在 `prefers-reduced-motion` 下退化为淡入。

---

## 5. 界面结构设计

### 5.1 主窗口（三栏 + 统一工具栏）

```
┌───────────────────────────────────────────────────────────────────────┐
│ ●●●  ‹ ›   [ 🔍 查词胶囊 (支持 翻译/全文 分段切换) ]      [分组][朗读][收藏][设置] │  统一工具栏 52px, regular material
├──────────────┬────────────────────────────────────────────────────────┤
│ 侧栏 236px   │  文章区（可滚动）                                        │
│ · 查询       │  ┌ 词典卡片：牛津高阶 ────────────────────────┐          │
│ · 收藏       │  │ 词头 28px  /ˌserənˈdɪpɪti/  [🔊][📋][➕Anki]│          │
│ · 历史       │  │ 释义正文 15px/1.65，图片、例句、词块自动排版 │          │
│ ───────────  │  └────────────────────────────────────────────┘         │
│ 分组         │  ┌ 词典卡片：朗文 ────────────────────────────┐          │
│ ● 全部       │  └────────────────────────────────────────────┘         │
│ ● 英汉双解   │                                    浮动 TOC ⇢ (右侧悬停出现)│
│ ● 专业词库   │                                                        │
│ ───────────  │                                                        │
│ 词典 Chips   │                                                        │
└──────────────┴────────────────────────────────────────────────────────┘
```

与 goldendict-ng 的关键差异：

1. **工具栏 1 行**（原为 2–3 行），返回/前进、查词胶囊、分组、动作按钮全部吸收进 unified toolbar；滚动时工具栏压缩为 40px（deference）。
2. **查词胶囊**：宽度 480–620px 自适应，内含分段控件（`词库 / 全文 / 翻译`）；输入时下拉为**联想面板**（headword list 复用内核 `HandleWindow` 逻辑，但以 QML Popup + 材质呈现）。
3. **词典 Chip 栏**：可折叠为 1 行、可展开为**多行网格**（对社区诉求的直接回应），Chip 显示「分类色点 + 名称 + 开关状态」，`Shift+Click` 进入 solo（保留原快捷键语义）。
4. **侧栏统一为「导航」**：查询 / 收藏 / 历史 / 分组 / 词典库；原 `QDockWidget` 全部取消，避免面板被拖散。

### 5.2 取词弹窗（Scan Popup）

- 无边框透明窗口，`QQuickWindow::translucentBackground` + 材质层；圆角 14、`popover` 阴影。
- 结构：顶部 26px 迷你工具条（复制 / 加入生词本 / 在新窗口打开 / 关闭，hover 显现）→ 单本词典内容 → 底部 `‹ ›` 翻页切词典（沿用 `Alt+↑/↓`）。
- 行为：鼠标移出 500ms 后自动隐藏（可设常驻）；多屏跟随光标所在屏；`Ctrl+双击` 钉住。

### 5.3 设置窗口

macOS System Settings 式：左 `List`（外观 / 词典 / 取词 / 快捷键 / 网络 / 扩展），右分组表单；顶部搜索框过滤设置项；所有外观项（主题、强调色、材质开关、字号、动效）即时预览，无需重启。

### 5.4 文章视图内的增强

- 由 shell 注入一段 `aqua-article.css` + 少量 JS（不改词典原始 HTML，只包一层 `<section class="gd-card">`），实现卡片化、锚点、目录、`mark.js` 高亮沿用现有实现。
- 阅读位置记忆、`Alt+↑/↓` 跳词典时改为 **平滑滚动 + 目标卡片描边脉冲 600ms**，替代原来的瞬移。

---

## 6. 实施路线图（约 10–12 人周）

| 里程碑 | 内容 | 产出/验收 | 估算 |
|---|---|---|---|
| **M0 基线** | 拉取 goldendict-ng，拆分 `gdcore` 静态库；CMake + vcpkg 跑通；tokens.json 落地 | 内核测试全绿；纯 QWidgets 壳可启动 | 1.5 周 |
| **M1 壳骨架** | QML `MainWindow`：统一工具栏 + 侧栏 + WebEngineView 加载 `gdlookup://`；查词/前进后退可用 | 能查词、能切组；60fps | 2 周 |
| **M2 材质与主题** | 三端材质实现（NSVisualEffectView / ShaderEffect / 降级）；深浅色 + 强调色跟随系统 | 截图对比原型稿，主观一致度 ≥90% | 1.5 周 |
| **M3 词典栏 & 收藏历史** | Chip 栏（多行/solo/拖拽排序）、收藏树、历史时间线分组（按天） | 覆盖原 dock 全部功能 | 2 周 |
| **M4 取词弹窗 & 全文/翻译** | ScanPopup、全文搜索面板、翻译模式分段控件、Anki 面板 | 与 ng 功能对齐度 100% | 2 周 |
| **M5 设置 & 打磨** | 设置窗口、快捷键可编辑、动效/reduce-motion、VoiceOver/UIA 无障碍、i18n（Crowdin 复用） | a11y 检查通过；崩溃率 < 0.1% | 1.5 周 |

**并行策略**：M2 的材质实现与 M3/M4 的模型层可并行；原型（`mockup/index.html`）作为设计基准，前端可先用 Web 验证交互，再翻译成 QML（本文档的 token 表两边共用）。

**度量指标**：冷启动 ≤1.5s（词典索引异步化，沿用 ng 的优化）；查词首屏 ≤120ms；滚动帧率 ≥58fps；内存相对 ng ±5% 以内。

---

## 7. 风险与对策

| 风险 | 影响 | 对策 |
|---|---|---|
| QtWebEngine 与 QML 混合渲染下窗口透明/材质冲突 | 毛玻璃失效或黑屏 | 材质层只用于 shell 区域；文章区不透明；Win 上先做 `DwmEnableBlurBehindWindow` 兜底；提供纯表面色降级开关 |
| 内核 `QWidget` 遗留（`HeadwordWindow`、`DictBar`）耦合 UI | 移植周期膨胀 | 先在 Bridge 层做"接口化"改造：把这些类逻辑与视图分离，再逐个替换视图 |
| SF Pro/SF Symbols 跨平台授权 | 法律风险 | 非 Apple 平台改用 Inter/MiSans + 自绘图标集；文档明确许可边界 |
| 老硬件 / Linux 无合成器 | 掉帧 | 材质分级（full / tinted / flat）；QML `RenderControl` 离屏缓存静态层 |
| mdx 词典 CSS 与卡片样式冲突 | 排版错乱 | 卡片样式作用域限定在 `.gd-card > header/.gd-body`，用户 CSS 优先级保留（延续 ng 的 user-style 机制） |
| 与上游 goldendict-ng 长期分叉 | 维护成本 | 内核以 submodule/patch series 方式跟进上游，Aqua 目录完全独立、不改上游文件 |

---

## 8. 下一步

1. 评审本方案与原型的视觉方向（确认：三栏 + 统一工具栏 + Chip 词典栏 + 卡片文章区）。
2. 确认 M0 的两个前置问题：**(a)** 是否允许把 goldendict-ng 作为 submodule 引入（GPLv3 兼容，需保持开源）；**(b)** 首发平台优先级（建议 macOS → Windows → Linux，材质体验由好到一般）。
3. 我可以立即开工：把原型细化成可交互的多页稿（设置窗口、取词弹窗、全文搜索），或直接搭 `M1` 的 QML 骨架代码。

参考：GoldenDict-ng 仓库 https://github.com/xiaoyifang/goldendict-ng ｜ 界面文档（[弹窗](https://xiaoyifang.github.io/goldendict-ng/ui_popup/) / [词头列表](https://xiaoyifang.github.io/goldendict-ng/ui_headwords/) / [全文搜索](https://xiaoyifang.github.io/goldendict-ng/ui_fulltextsearch/) / [工具栏](https://xiaoyifang.github.io/goldendict-ng/ui_toolbar/) / [快捷键](https://xiaoyifang.github.io/goldendict-ng/ui_shortcuts/)）｜ Apple HIG Materials & Liquid Glass https://developer.apple.com/design/human-interface-guidelines/materials

---

> 本文为 2026-11 初版方案，现状与最新计划见 [roadmap.md](../roadmap.md)。
