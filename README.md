# GoldenDict++ — Aqua Shell

以 [goldendict-ng](https://github.com/xiaoyifang/goldendict-ng) 为功能基线、遵循 Apple 设计语言（HIG）的现代化词典外壳。方案见 [`docs/design-proposal.md`](docs/design-proposal.md)，视觉稿见 [`mockup/index.html`](mockup/index.html)。

**状态**：M0 词典引擎 ✅ · M1 壳骨架 ✅ · M2 材质/主题 ✅ · M3 词典栏/历史/收藏 ✅ · M4 取词浮窗 ✅ · M5 设置窗口 ✅ · M6 全文/翻译/发音 ✅ · M7 发布 ✅（绿色包 + SHA256；安装包/自动更新未做）。

![浅色](docs/screenshots/aqua-m3-light.png)
![深色](docs/screenshots/aqua-m3-dark.png)

## 许可证

本项目以 **GNU GPL v3** 发布（见 [LICENSE](LICENSE)）：界面外壳自研，词典引擎层计划引入 [goldendict-ng](https://github.com/xiaoyifang/goldendict-ng)（GPLv3）编译为 `gdcore`。

## 架构（方案 B：QML 外壳 + C++ 引擎）

```
src/dict/    词典格式层（每种格式一个子目录，统一实现 DictSource 接口）
  dictsource.h          格式接口：name/description/wordCount/lookup/suggestions
  formatregistry.{h,cpp} 格式注册表 + 扫描 glob + 按后缀分派
  textutil.{h,cpp}      文本格式共用：折叠键、HTML 转义、二分查找
  stardict/  StarDict  .ifo/.idx/.dict[.dz]（dictzip 分块随机访问）
  mdict/     MDict     .mdx 2.x（RIPEMD-128 解 Encrypted=2、zlib 块、UTF-8/16/GBK）
  dsl/       ABBYY DSL .dsl（UTF-16LE/UTF-8，标签映射 HTML）
  xdxf/      XDXF      .xdxf（QXmlStreamReader，内联标签转 HTML）
  dictd/     dictd     .index + .dict[.gz]
src/core/   上层服务（不含 UI、不含格式细节）
  dictlibrary.{h,cpp}   词典库：递归扫描、启停持久化、跨词典查询；同时是 QML 词典模型
  articlehtml.{h,cpp}   文章 HTML 生成（Aqua 卡片 CSS、深浅色调色板、居中空状态）
src/bridge/  AquaTheme（令牌/系统强调色/持久化）· AquaApp（原生窗口 chrome）·
             LookupController · HistoryController · FavoritesController
src/qml/     Main（无边框三栏 + 玻璃 chrome）· ArticleWeb（QtWebEngine）·
             GlassBar（实时背景模糊）· SettingsWindow · ScanPopup ·
             CapsuleSearchField / SidebarView / DictChipBar / AquaIcon …
```

关键实现：

- **文章区 = QtWebEngine**：渲染 `articlehtml` 生成的文档，真实词典的 HTML/表格/图片原样呈现，外链自动交给系统浏览器。
- **毛玻璃**：`GlassBar` 用 `ShaderEffectSource` 采样滚动内容 + `MultiEffect` 模糊 + tint；可关闭，软件渲染自动降级。
- **无边框窗口**：`Qt.FramelessWindowHint` + 自绘红绿灯（关闭/最小化/缩放）、工具栏空白区拖动（`startSystemMove`）、八向原生缩放手柄（`startSystemResize`）、Win11 圆角与暗色边框（`DwmSetWindowAttribute`）。
- **主题**：深浅色跟随系统，强调色读取 Windows DWM `AccentColor`（亮度异常回退 Apple 蓝）；模式/侧栏宽/材质/取词开关均通过 `QSettings` 持久化。

## 支持的词典格式

| 格式 | 后缀 | 状态 | 说明 |
|---|---|---|---|
| StarDict | `.ifo` + `.idx` + `.dict[.dz|.gz]` | ✅ | dictzip 分块随机访问、gzip 整卷 |
| MDict | `.mdx`（引擎 2.x） | ✅ | zlib/无压缩块、Encrypted=1/2、UTF-8/16LE/GBK；MDD 资源未接入 |
| ABBYY Lingvo DSL | `.dsl` | ✅ | UTF-16LE/UTF-8、[b]/[i]/[c]/[[link]] 标签转 HTML |
| XDXF | `.xdxf` | ✅ | XML、内联标签转 HTML |
| dictd | `.index` + `.dict[.gz]` | ✅ | 纯文本索引 + 数据块 |
| EPWING / ZIM / Babylon BGL / MDX 3.0 / LZO | — | 🟡 | 上游引擎（gdcore）已支持，接线中 |

> ⚠️ **内置 MDX 解析器尚不完整**：词典头/索引解析有缺陷（词条表几乎为空 → 查询 0 命中）。
> 因此**默认构建即启用 gdcore**（`build-upstream/gdcore.lib` 存在时自动 ON）。
> 仅内置的对照构建：`cmake --preset builtin-release`。

**可选：接入 goldendict-ng 引擎（gdcore）**

`-DGDPP_WITH_GDCCORE=ON` 时，MDX 交给上游引擎解析，内置解析器保留为回退路径。上游引擎额外带来：

- **MDD 资源**（图片/CSS/脚本体）——内联为 `data:` URI 交给 WebEngine；发音文件保留 `gdau://`/`snd://` 链接，由播放器按需读取
- LZO 压缩、MDX 3.0、后续可扩展 EPWING/BGL/ZIM
- 实测 F:\DICT：**36 本词典 / 1236 万词条 / 0 错误**（内置解析器为 35 本 / 29.7 万词条；差额主要是一部诗词全文词典的完整索引）

构建步骤见 [docs/gdcore-plan.md](docs/gdcore-plan.md)：先编 `goldendict-ng` 产出 `build-upstream/gdcore.lib`，再以该选项配置本项目。

新增格式只需：`src/dict/<id>/` 实现 `DictSource` → 在 `formatregistry.cpp` 的 `all()` 与 `open()` 注册，UI 与词典库无需改动。
## 设置与词典管理

设置窗口（`Ctrl+,`）采用 macOS System Settings 布局：左侧分类导航 + 右侧分组表单，共五页：

| 页面 | 内容 |
|---|---|
| 外观 | 主题（跟随系统/浅色/深色）、强调色预览（读取系统强调色，低饱和度自动回退 Apple 蓝）、毛玻璃开关、侧栏宽度 |
| 词典库 | 文件夹增删（FolderDialog 添加 / 打开资源管理器 / 移除）、词典搜索、逐本启停、「全部启用/停用」、词条数/体积/路径、加载失败原因、上次扫描时间 |
| 取词 | 取词弹窗开关、自动隐藏、打开测试弹窗 |
| 快捷键 | 全局取词热键 **Ctrl+Alt+Q**（读剪贴板）、目录与导航快捷键清单 |
| 关于 | 版本、Qt 版本、词典统计、数据目录 |

词典管理的能力边界（`DictLibrary`）：递归扫描 `*.ifo`、启停状态与文件夹持久化（QSettings）、单本重新加载、按文件夹统计、`Q_INVOKABLE items(filter)` 供搜索列表使用；加载失败的词典会保留错误信息并在设置页标红展示，不会拖垮其他词典。

![设置·外观](docs/screenshots/settings-light.png)
![设置·词典库](docs/screenshots/settings-dicts-light.png)

## 构建与部署（Windows / MSVC / Ninja）

### 从 GitHub 克隆后构建（源码精简模式）

仓库**不包含** `third_party/`、`build-upstream/`（上游 goldendict-ng 源码与 vcpkg 导出体积过大），
因此克隆后默认只能构建「内置解析器」精简模式：

```powershell
cmake --preset builtin-release          # 或手动 -DGDPP_WITH_GDCCORE=OFF
cmake --build build/builtin
```

该模式可运行 UI/设置/取词/翻译/正则/模糊等全部功能，但内置 MDX 解析器不完整
（完整 MDX/MDD 需要 gdcore 引擎）。启用完整引擎：

1. 按 [docs/gdcore-plan.md](docs/gdcore-plan.md) 准备 `third_party/goldendict-ng`
   与 `build-upstream/gdcore.lib`；
2. `cmake --preset msvc-release`（自动 `GDPP_WITH_GDCCORE=ON`）或手动加
   `-DGDPP_WITH_GDCCORE=ON` 配置。

GitHub Actions 的 `windows-build` 工作流使用精简模式构建并运行 `ctest`
（`normalize` + `startup_smoke`）。

### 从源码构建（完整模式，含引擎）


Qt 6.9.3 模块：qtbase、qtdeclarative、qtshadertools、qtimageformats、qtwebengine、qtwebchannel、qtpositioning、qtsvg；启用 gdcore 时还需 **qt5compat、qtmultimedia**（上游依赖）。另需 VS2026、CMake ≥3.22、Ninja。

```powershell
python .tools/aqt.py install-qt windows desktop 6.9.3 win64_msvc2022_64 -O D:\env\Qt6 ^
  -m qtshadertools qtimageformats qtwebengine qtwebchannel qtpositioning

cmd /c 'call "…\vcvars64.bat" && cmake -S . -B build\msvc -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:\env\Qt6\6.9.3\msvc2022_64 ^
  && cmake --build build\msvc'
```

**依赖自动拷贝**（两种方式，均已接入 CMake）：

1. 构建后自动 `windeployqt`：每次编译完成会把 Qt 运行时（DLL、插件、QML 模块、WebEngine 资源）拷到 exe 旁边，`build\msvc\goldendictpp.exe` 直接双击即可运行，**无需 Qt PATH**。开关：`-DGDPP_DEPLOY_RUNTIME=OFF` 关闭；首次约拷贝 300MB，之后增量。
2. 独立分发包：`cmake --install build\msvc --prefix dist` → `dist\bin\` 自包含（383MB），可拷给任何 Win10/11 机器直接运行。

两条路径都已实测：在 `PATH` 中剔除 Qt 后从部署目录与 dist 目录分别启动，WebEngine 文章渲染正常（日志 `AQUA-WEB loaded, cards: 1`）。

**用 CLion 开发**：仓库自带 `CMakePresets.json`，打开项目即可在 CMake 面板选择
`msvc-release-local`（日常）/ `msvc-debug-local`（断点调试）/ `gdcore-release-local`（上游引擎）三个预设，
构建后自动部署运行时、无需配置 PATH。详见 [docs/clion.md](docs/clion.md)。

## 词典

- 默认扫描 `文档\AquaDicts`；环境变量 `AQUA_DICTS=path1;path2` 追加。
- 支持 StarDict：`*.ifo + *.idx[.dz] + *.dict[.dz|.gz]`；`testdict/` 内有可用的样例词典。
- 设置 → 词典库：添加文件夹（FolderDialog）、重新扫描、逐本启停。

## 无头自测

```powershell
$env:AQUA_SMOKE="1"; $env:AQUA_THEME="dark"; $env:AQUA_DICTS="…\testdict"; $env:AQUA_SHOT="shot.png"
.\build\msvc\goldendictpp.exe     # 截图 + 状态行；日志中 AQUA-WEB loaded, cards: N 表示文章已渲染
$env:AQUA_DEMO_SCROLL="1"         # 非 smoke 运行：滚动文章验证毛玻璃
$env:AQUA_SHOT_WINDOW="Aqua 设置"  # 改截设置窗口
$env:AQUA_SHOT_PAGE="dicts"        # 设置窗口直接打开词典库页
```

## 路线图

当前**唯一有效的路线图见 [docs/roadmap.md](docs/roadmap.md)**（含决策记录、功能矩阵、按优先级排列的剩余工作与里程碑）。
摘要：

| 里程碑 | 状态 | 备注 |
|---|---|---|
| M0 词典引擎 | ✅ | gdcore（goldendict-ng）：36 本 / 12,361,403 词条 / 0 错误；MDD 图片/样式内联 data URI，音频走播放器 |
| M1 壳骨架 | ✅ | 统一工具栏 / 侧栏 / 文章区 / 主题 / 快捷键 |
| M2 材质与主题 | ✅ | 玻璃条 + 降级、系统强调色、无边框 + 原生缩放、设置持久化 |
| M3 词典栏·收藏·历史 | ✅ | 启停/搜索/统计；分组过滤；Chip 拖拽排序（C++ 命中测试）+ 右键菜单；历史/收藏单条删除·清空·Markdown 导出（收藏已持久化） |
| M4 取词浮窗 | ✅ | 浮窗 + 剪贴板划词 + Ctrl+C+C 连按取词（默认关）+ 可配置全局热键（默认 Ctrl+Alt+Q）+ 自动隐藏（默认关） |
| M5 设置窗口 | ✅ | 五页（外观/词典库/取词/快捷键/关于） |
| M6 全文·翻译·发音 | ✅ | 全文（Xapian）、翻译（离线逐词释义）、发音（QAudioDecoder→QAudioSink）均可用 |
| M7 发布 | ✅ | `scripts/package.ps1` 生成绿色包（含 OpenCC 数据、英文翻译、version.txt、SHA256SUMS）；安装包/自动更新未做 |
英文界面：![English UI](docs/screenshots/ui-en.png)

索引速度与优化建议见 [docs/index-performance.md](docs/index-performance.md)。


### 查词语法（单词语法增强）

| 输入 | 含义 | 示例 |
|---|---|---|
| `词` | 普通查词（含全半角/大小写/简繁/英文词形变体） | `apple`、`汉语` |
| `re:<表达式>` 或 `regex:<表达式>` | 按**正则**匹配所有词典的词条（不区分大小写） | `re:^apple`、`re:.*tion$`、`re:^[a-c].*` |
| `~<单词>` 或 `fuzzy:<单词>` | **模糊**匹配（纠正拼写错误，编辑距离 1–3） | `~aple` → apple、`~兴高` → 高兴 |

结果按词典分组显示为可点击的词条 chip，点击即查该词。

性能：正则首查会为每本词典建立词表缓存（36 本共约 191 MB，
位于 settings 同目录 `headwords/`），首次约 12 秒；之后每次约 2 秒。
模糊查询每次约 0.02–0.3 秒。适合单词而非整句。

## 已知限制

- **内置 MDX 解析器不可用**（头/索引解析缺陷，查询恒 0 命中）——已冻结，MDX 一律走 gdcore；见 roadmap 的 D1。
- MDD 图片/样式已内联；发音已接线（卡片头「▶ 发音」、词条内联 `▶`、Alt+S），词典包不含音频数据时会提示。
- 查询自动尝试 全半角/大小写/简繁/英文词形 变体并合并结果（页面提示"已按 X 检索"）；建议按跨词典权重排序。`全文` 索引见下。`词库 / 全文 / 翻译` 三个 tab 均可用；`全文` 需先在 设置 → 词典库 → 全文索引 建立索引（首次较慢，索引持久保存）；翻译为离线逐词释义（非机器翻译）。
- 分组、Chip 拖拽排序、MDD 发音播放、翻译 tab、Ctrl+C+C 取词、历史/收藏管理、检索归一化、中英文界面、发布打包均已完成；EPWING/ZIM 尚未实现。
- ~~大小写/全半角/简繁转换未接入查询~~ 已接入（OpenCC 数据随程序部署）。
