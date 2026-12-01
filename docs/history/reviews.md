> **历史文档（归档）**：本文保存 2026-11-30 至 2026-12-01 的历次路线图复核与阶段快照，
> 仅用于追溯。**当前路线图**见 [../roadmap.md](../roadmap.md)，决策见
> [../decisions.md](../decisions.md)，验收记录见 [../plan-review.md](../plan-review.md)。

# 路线图（2026-11-30 第三次复核）

> 本文是当前**唯一有效的路线图**。`design-proposal.md`（初版方案）与 `audit.md`（阶段审计）
> 保留作为历史文档；`gdcore-plan.md` 是引擎接入的工程日志。
> 本次复核（第三次）核对结果：
> - `AQUA_DIAG`：36 本 / 12,361,403 词条 / 0 错误，分组与顺序输出正常
> - `settings.ini` 实测：`scan/hotkey=Ctrl+Alt+Q`、`scan/doubleCopy=false`、`[audio] device=`（跟随系统默认，未主动写设备）、`[favorites] entries` 已持久化
> - 导出目录 `AppData/LocalLow/GoldenDictPP/Aqua/exports/` 已有历史/收藏 Markdown
> - 测试期间创建的 MW/OALD 分组已清理，`[groups]` 恢复为空
> - README 里程碑（M0–M7）与本文同步

## 0. 现状速览（全部为实测数据）

| 维度 | 状态 |
|---|---|
| 词典引擎 | goldendict-ng `gdcore.lib`（66.5 MB）：**36 本 / 12,361,403 词条 / 0 错误** |
| 资源（MDD） | 图片/CSS/JS/字体内联为 data URI；**音频链接不内联**，保留 `gdau://`/`snd://` 交给播放器 |
| 发音 | `QAudioDecoder` 解码 → `QAudioSink` 输出（设备首选格式）；卡片头「▶ 发音」+ 词条内联喇叭改写 + 工具栏 Alt+S；失败/缺数据弹 toast；设置里可选设备、可测试发音 |
| 界面 | 无边框 + 实时毛玻璃 + 深浅色 + 系统强调色；设置五页；**统一 Aqua 控件**（按钮/步进器/下拉框）；**全局间距度量**（`Metrics.qml`：控件高/圆角/卡片间距/页边距/列表节奏）；词典栏高度可拖拽并持久化 |
| 检索 | 词库 / 全文（Xapian）/ 翻译（离线逐词）三个 tab 全部可用；**词典分组过滤**可用 |
| 词典排序 | Chip 右键菜单：左移/右移/置顶/置底（持久化）；**横向拖拽已下线**（坐标换算不可靠） |
| 取词 | 浮窗 + 剪贴板划词 + **Ctrl+C+C**（默认关）+ **可配置全局热键**（默认 Ctrl+Alt+Q）+ 自动隐藏（默认关） |
| 导航 | 前进/后退 + `Alt+←/→` + 历史持久化 |
| 输入 | 前缀建议（过滤噪声）、↑/↓ 选择、Enter 提交、IME 实测可用 |
| 构建 | CMake Presets、windeployqt 自包含、CLion 文档；`build/msvc` 与 `build/gdcore` 两套配置均通过 |

## 1. 决策记录

| 编号 | 决策 | 理由与影响 |
|---|---|---|
| **D1** | 内置 MDX 解析器冻结 | 实测解析错误（词典词条数严重偏少、查询恒 0 命中）；gdcore 完整正确。内置解析器仅保留给非 MDX 格式与极端回退。若脱离 gdcore 需重写 header/key-block/record-block（估 3–5 天）。 |
| **D2** | 取词弹窗默认关闭、不抢焦点 | 旧逻辑判断"是否在别的应用复制"不可靠。 |
| **D3** | 路线图只记录实测状态 | 数字一律以 `AQUA_DIAG` 实测为准。 |
| **D4** | 发音用 `QAudioDecoder` + `QAudioSink`，不用 `QMediaPlayer` | 本机 `QMediaPlayer` 只推进位置不出声（解码正常、status→EndOfMedia）；同一 PCM 数据走 `QAudioSink` 正常。 |
| **D5** | **不修改系统音频配置** | 早前为排查静音曾临时解除静音/调音量，已移除；`ensureEndpointAudible` 只读状态。应用内设备选择默认"跟随系统默认"。 |
| **D6** | 不引入 WebChannel 页面桥 | 该 Qt/WebEngine 组合下 QWebChannel 注入会崩溃（0xC0000005）；改用**渲染期重写 HTML** 把词典自带喇叭改成 `▶` 锚点，走已稳定的导航路径。 |

## 2. 功能矩阵

| 功能 | 状态 | 证据 / 缺口 |
|---|---|---|
| 多格式加载（mdx/bgl/xdxf/dictd/sdict，经 gdcore） | ✅ | DIAG 36 本 0 错误 |
| MDD 资源（图片/样式/字体） | ✅ | 内联 data URI；Oxford `oalecd9.css`=8221 B、`oalecd9.js`=384 B 实测可读 |
| 多词典联合查询 + 分词典卡片 | ✅ | 苹果 → 15/36 命中 |
| 词典自定义标记规范化 | ✅ | xhtml:a → `<a>`；牛津 `d:/x:/xi:/v:` → `entry://词`；help*/addexample/addid → 失效占位 |
| 文章内超链接 | ✅ | gdlookup/entry/bword/相对链接 → 跳词；https → 外部；mailto/javascript → 拦截；页内锚点放行 |
| 词典内联发音喇叭 | ✅ | 三种写法（audio href、`<img src="sound:…">`、onclick 内音频路径）统一改写为 `▶`；仅在有真实音频数据时显示 |
| 发音播放 | ✅ | `QAudioDecoder`→`QAudioSink`；卡片头「▶ 发音」、内联 `▶`、Alt+S；失败→toast（含"缺少 Sound.mdd"提示） |
| 发音设备选择 / 测试发音 | ✅ | 设置 → 外观；设备列表来自 `QMediaDevices`；测试发音只播放不改系统音量 |
| 前缀建议 + 键盘选择 | ✅ | 已过滤非前缀噪声 |
| 全文检索（"全文" tab） | ✅ | gdcore + Xapian；设置里建索引（后台+进度）；结果按词典分组、点词回跳 |
| 翻译模式（"翻译" tab） | ✅ | 离线逐词释义；英文按词、中文前向最大匹配；按语言优选词典（英文→英汉双解，中文→现代汉语词典） |
| 词典分组 | ✅ | 设置里新建/勾选成员；侧栏点分组过滤查询范围（持久化） |
| 词典 Chip 排序 | ✅ | 横向拖拽改序（C++ 命中测试：QCursor::pos + QQuickItem 矩形，行感知），落点持久化；右键菜单保留作替代 |
| 词典栏（Chip 栏）高度 | ✅ | 拖栏顶边调整，36–220（展开 60–420），持久化；交互期间关闭毛玻璃防闪 |
| 收藏 / 生词本 | ✅ | 增删、清空、Markdown 导出；已补持久化（之前仅内存） |
| 历史 | ✅ | 持久化 + 前进后退 + 单条删除/清空/Markdown 导出 |
| 取词浮窗 | ✅ | 默认关闭；Ctrl+C+C 与全局热键均可在 设置→取词 中开关/修改 |
| 全局热键可配置 | ✅ | 设置 → 取词 → 全局热键（录制对话框），RegisterHotKey 解析 Ctrl/Alt/Shift/Win + 字母/数字/F1–F24 |
| EPWING（.ebz） | ⬜ | 需先解包为 eb 目录 |
| ZIM / SLOB | ⬜ | 工厂多一个参数待确认 |
| i18n / 无障碍 / 快捷键可编辑 | ⬜ | 中文硬编码 |
| 打包发布（dist / 安装包） | 🔶 | dist 自包含可用；无安装包、无升级 |

## 3. 剩余工作（按优先级，重新排序）

### P0 一致性收尾（先做，避免"功能半成品"）

1. ~~**Chip 拖拽重做**~~ ✅ 已完成（C++ 命中测试）
   - 新增 `ChipDragHelper`（`src/bridge/chipdraghelper.{h,cpp}`）：`QCursor::pos()` →
     `QQuickWindow::mapFromGlobal()` → 按 `QQuickItem::mapToScene()` 快照的芯片矩形做行感知命中，
     返回最终模型索引；QML 只画插入线并调用 `moveDictionary`。
   - 插入线坐标修正：`markerPoint()` 是 Flow 局部坐标，标记画在 bar 上，需叠加 `chipsFlow.x/y`，并对齐芯片顶部（高 24）；横跨行验证均在目标芯片正上方。`, `r`n  - 实测：行内向右 0→3、行内向左 2→0、跨行 0→8（第二行第 4 槽）均一次到位；
     拖拽中插入线画在目标行（`docs/screenshots/chip-drag-cpp.png`）。
   - 调试钩子：`AQUA_DRAG_DEBUG=1` 打印每枚芯片矩形与落点计算。

2. ~~**无音频词典的可视提示**~~ ✅ 已完成（音频可用性改为缓存 + 后台探测）
   - `audioAvailable(url)`：命中缓存即返回；未知则**派发 QtConcurrent 探测**并立即返回 false
     （`lookup` 中绝不阻塞），探测完成后 `audioProbeFinished()` 让控制器延迟 120ms 重绘
   - 卡片头 🔊 与正文内联 `▶` 都只对"已知有数据"的 URL 渲染；OALD9 这类包不再出现无效按钮
   - 正文改写只用已知缓存，避免为一个页面里的每个链接都派发探测
   - 实测：OALD `apple` → `▶` 数量 0；M&W `apple` → 首帧隐藏、探测后重绘出现 2 个（头 + 内联）
   - 截图：`docs/screenshots/oald-no-audio.png`

3. **设置页发音行文案与默认值**
   默认应为「跟随系统默认」，不要在首次运行改动任何系统音频设置（已满足）。
   *验收*：全新配置启动后 `settings.ini` 无 `[audio] device=` 主动写入。

### P1 可用性打磨（4、5 已完成；仅剩可选的 6）

4. ~~**取词习惯化**~~ ✅ 已完成
   - `Ctrl+C+C`：`WH_KEYBOARD_LL` 低层键盘钩子检测两次 Ctrl+C（550ms 内），仅在本应用不在前台时触发；
     设置 → 取词 → 「连按 Ctrl+C 取词」开关（默认关，持久化 `scan/doubleCopy`）
   - 全局热键可配置：设置 → 取词 → 全局热键「修改」，弹出录制对话框（需含修饰键），
     冲突时提示且保留原热键；持久化 `scan/hotkey`
   - 测试钩子：`AQUA_HOTKEY=Ctrl+Alt+J`、`AQUA_DOUBLE_COPY=1`
5. ~~**历史/收藏管理**~~ ✅ 已完成
   - 历史：单条删除（行尾 ×）、清空、导出 Markdown
   - 收藏：单条删除、清空、导出 Markdown；**补齐持久化**（`[favorites] entries`，此前只在内存）
   - 导出目录多级回退：Documents/AquaExports → AppLocalData → 设置目录/exports（受限环境可用）
   - 测试钩子：`AQUA_FAV=<词>`、`AQUA_EXPORT=history|favorites`、`AQUA_PAGE=favorites|history`
6. **发音增强**（P1 唯一剩余项，可选）：无音频数据时回退系统 TTS 或在线 TTS；发音历史/慢放。
   现状：缺数据时仅 toast 提示，不做替代发音。
   *估*：TTS 回退 0.5–1 天（Windows SAPI / `QTextToSpeech` 可用性需先验证）。

### P2 检索能力

7. ~~**词形还原**~~ ✅ 已完成（内置启发式 + 不规则表）
   - 英文：`-s/-es/-ies/-ves/-ed/-ing/-er/-est/-ly` 去词尾、双写辅音还原、补 `e`，外加 52 个不规则词（went→go、children→child…）
   - 中文：OpenCC s2t/t2s（`s2t.json`/`t2s.json` 随程序部署到 `opencc/`，缺失时自动降级）
   - 查询策略：原拼写 + 归一化变体**合并**（按词典去重、原样优先），页面顶部提示"已按「X」检索"
8. ~~**文本归一化**~~ ✅ 已完成：NFKC 全半角折叠、大小写变体、简繁互转
9. ~~**建议权重排序**~~ ✅ 已完成：跨词典按「精确匹配 > 大小写前缀 > 折叠前缀」+ 词典权重 + 词长 + 稳定性排序；输入为英文变形时同时用词干取建议

### P3 格式扩展

10. **EPWING**：`.ebz` 自动解包（或提示需解包）。
11. **ZIM / SLOB**：确认工厂多余参数后接线。
12. **BGL 实测**：接线已完成但缺样本验证。

### P4 工程与发布

13. ~~**i18n**~~ ✅ 已完成
    - `translations/aqua_en_US.ts`（146 条）+ `translations/en_US_map.json` 英文映射
    - `scripts/update-translations.ps1`：lupdate → 填词 → lrelease
    - CMake 构建期自动 lrelease 并部署到 `bin/translations/`
    - 设置 → 外观 → 语言（跟随系统 / 中文 / English，重启生效）
    - 关键控件补 `Accessible.name`（图标按钮/搜索框/词典芯片）
14. ~~**发布**~~ ✅ 已完成（绿色包）
    - `scripts/package.ps1`：cmake install + 引擎 DLL + OpenCC 数据 + version.txt + SHA256SUMS + zip
    - 版本号单一来源 CMake `project(VERSION 0.3.0)` → `GDPP_VERSION` → 关于页/version.txt
    - 产物 `dist/GoldenDictPP-<ver>-win64/bin/goldendictpp.exe` 已实测可独立运行
    - 文档 `docs/release.md`；安装包/自动更新未做（见限制）
15. ~~**测试**~~ ✅ 已完成（ctest 可跑）
    - `tests/core/normalize_test.cpp`：12 条断言覆盖 NFKC/大小写/词形还原/简繁互转
    - `ctest` 注册 `normalize`（通过）；`dictionary_smoke` 需真实样本，默认 DISABLED
    - 测试目标自动复制 `opencc.dll` 与 `opencc/` 数据

## 4. 里程碑建议（按实际进度重新估算）

| 里程碑 | 内容 | 预估 |
|---|---|---|
| M1 收尾 | P0-1、P0-2、P0-3 | ✅ 已完成（2026-11-30） |
| M2 取词 2.0 | P1-4、P1-5 | ✅ 已完成（2026-11-30） |
| M3 检索增强 | P2-7、P2-8、P2-9 | 3–5 天 |
| M4 格式扩展 | P3-10、P3-11、P3-12 | 3–5 天 |
| M5 发布 | P4-13、P4-14、P4-15 | ✅ 已完成（2026-11-30） |

## 5. 已知缺陷清单（不含已修复项）

- 内置 MDX 解析器不可用（D1：冻结）
- ~~Chip 横向拖拽未实现~~ ✅ 已用 C++ 命中测试重做（P0-1 完成）
- Oxford OALD9 该安装包**不含发音数据**（数据问题）：不显示 🔊 按钮，词典自带内联喇叭点击时 toast 说明缺数据
- `QMediaPlayer` 在本机不出声（已改走 QAudioSink，D4；QMediaPlayer 仅保留兜底）
- 个别 MDX 图片资源未命中（名称无扩展名/大小写不一致）
- 无 MDD 样式的词典（如 Merriam-Webster）排版退化，内容正确
- ~~建议下拉按词典顺序拼接~~ ✅ 已做跨词典打分排序
- ~~历史/收藏无单条删除与导出~~ ✅ 已实现（含 Markdown 导出）；收藏已持久化
- ~~大小写/全半角/简繁转换未接入查询~~ ✅ 已接入（见 P2-7/8）
- 取词弹窗在部分全屏应用上可能不显示（需白名单）

## 6. 验证方式（当前可用钩子）

| 钩子 | 用途 |
|---|---|
| `AQUA_DIAG=1` | 词典统计（本数/词条/分组/顺序） |
| `AQUA_WORD=词` | 启动即查询；配合 `AQUA_DUMP_HTML` 导出页面 |
| `AQUA_LINK_PROBE=词` / `AQUA_AUDIO_PROBE=1` | 链接分类统计 + firstAudio + 播放结果 |
| `AQUA_MDD_PROBE=词` | MDD 引用/解析统计 |
| `AQUA_PLAY_WORD=词` + `AQUA_AUDIO_DEBUG=1` | 发音解码/输出诊断（设备/格式/峰值/sink 状态） |
| `AQUA_TEST_TONE=1` | 合成音测试（QAudioSink 独立通道） |
| `AQUA_AUDIO_DEVICE=<名称子串>` | 切发音设备 |
| `AQUA_XLATE=文本` + `AQUA_MODE=2` | 翻译页渲染 |
| `AQUA_SHOT` / `AQUA_SHOT_WINDOW` / `AQUA_SHOT_PAGE` | 无头截图 |
| `AQUA_CLICK_LINK=前缀` | JS 点击首个匹配链接（自定义 scheme 的 JS 导航不可靠，仅辅助） |
| `AQUA_DRAG_DEBUG=1` | Chip 拖拽：打印芯片矩形、光标→scene 换算与落点索引 |
| `AQUA_HOTKEY=<组合>` / `AQUA_DOUBLE_COPY=1` | 设置全局热键 / 开启 Ctrl+C+C |
| `AQUA_QUERY=<词>` / `AQUA_SUGGEST=<前缀>` | 直接验证查询变体合并与建议排序（不启动 WebEngine） |
| `AQUA_PATHS=1` / `AQUA_SETTINGS=<ini>` | 打印激活分组、分组成员与词典路径；用隔离 INI 做分组/侧栏测试 |
| `AQUA_FAV=<词>` / `AQUA_EXPORT=history\|favorites` / `AQUA_PAGE=...` | 收藏、导出、启动页测试 |


## 第九次复核（生词本与侧边栏）

实测方式：真实鼠标点击 + 隔离 settings.ini（`AQUA_SETTINGS`）+ 钩子断言。

修复：
- 侧栏页签从 4 个（查询/收藏/历史/生词本）收敛为 3 个（查询/生词本/历史）；
  原“生词本”页签被映射到历史页，且“收藏”与“生词本”是同一份数据。
- 侧栏底部统计改为实时数据（原硬编码“索引 1.8 GB / 今天 09:41”）；
  词条数用千分位（原 `Number.toLocaleString()` 输出 `1.23614e+07`）。
- 生词本行内左侧星标按钮被整行 MouseArea 盖住，点击只会跳查询；已调整层级。
- 工具栏星标不随收藏增删刷新；新增 `revision` 属性并让绑定依赖它。
- `Ctrl+D` 在无当前词时会把空串写入生词本；QML + `FavoritesController` 双重空值保护。
- 分组成员路径与扫描路径分隔符不一致（`\` vs `/`）时过滤为空；
  `visibleInGroup` / `groupCount` / `setGroupMember` 统一做路径归一化。
- 分组激活时标题栏命中数显示 `x / 36`；改为 `x / visibleDictCount`（分组内词典数）。

已验证：收藏增删、持久化、导出（Markdown 路径返回）、生词本行点击、
侧栏页签切换、分组计数与过滤、`全部词典`/分组来回切换。

## 第十次复核（索引系统）

索引实现（沿用 goldendict-ng / Xapian）：

| 项 | 结论 |
|---|---|
| 谁支持全文 | `dynamic_cast<BtreeDictionary*>` 的格式（MDX/StarDict/DSL/XDXF/Dictd 等） |
| 索引位置 | `%LOCALAPPDATA%Low/GoldenDictPP/Aqua/gdcore-index<md5>_FTS_x`（Xapian DB）+ 词典旁 `<dict>.toml` 写 `fts = true` 作为启用标记 |
| 建立方式 | 设置 → 词典库 →「建立全文索引」；后台 `QtConcurrent`，逐词典 `makeFTSIndex`，状态通过 `ftsStatusChanged` 回传进度 |
| 增量 | 已完成的词典跳过；仅未建索引的词典参与 |
| 持久化 | 重启后 `ftsReadyCount()` 由 `haveFTSIndex()`（toml 标记 + DB 完整性）恢复，实测 3/3 保持 |
| 查询 | `Dictionary::getSearchResults` → 取 `FtsHeadword` 列表；结果按词典分组渲染为 chip → `entry://` 链接 |
| 相关性 | 由 Xapian 排序，UI 仅按词典分组展示 headword |

实测（隔离配置，3 本小词典共 13,362 词条）：
- 建索引：`FTS ready=3 total=3`，耗时数秒
- 查询「高兴」：1 本命中、13 条，约 **104 ms**；「副词」：20 条（每词典上限），约 100 ms
- 索引期间/之后 UI 无崩溃；重启后索引仍在
- 每 ~30 ms 打开一个 Xapian DB，36 本全部建索引时单次搜索约 1 s：原先在 UI 线程直接跑会卡顿，
  已改为**先渲染「正在检索…」占位页，再延迟 20 ms 执行同步扫描并替换结果**，并有同词缓存
- 无索引时页面提示已改为「尚未建立全文索引…」（此前误显示"没有命中"）

已知问题（待后续处理）：
1. ~~**全文结果 chip / 文章内 `entry://` 链接点击未跳转**~~ ✅ 已修复（改用 https 哨兵）
   - 根因：Chromium 从 `file://` 文档导航到未注册的自定义 scheme 时在
     `navigationRequested` 之前就拦截（注册 scheme 后则直接加载错误页/空白页），
     尝试 `QWebEngineUrlScheme` + `QWebEngineUrlSchemeHandler` 均不可靠。
   - 方案：`ArticleHtml::rewriteCustomLinks()` 把文章与全文页里所有非 http(s)
     的自定义 scheme href 重写为 `https://aqua.invalid/link?u=<percent-encoded>`；
     https 导航一定到达 `WebEngineView.navigationRequested`，QML 解析回原 URL，
     交给 `AquaApp::resolveArticleLink` 路由（查词/发音/外链/屏蔽），再
     `request.reject()` 并调用对应动作。全文结果页、变体提示、文章内交叉引用统一生效。
   - 顺带修正注册 scheme 规范化带来的 `entry://word/` 尾斜杠（LinkUtils 统一 trim）。
   - 测试钩子 `AQUA_CLICK_LINK` 改为一次性触发（否则每次页面加载都会连锁点击）。
2. ~~全文索引无取消/暂停~~ ✅ 已加取消（设置页「取消建立」，取消后下次只补未完成的）
3. ~~索引目录不受 `AQUA_SETTINGS` 隔离~~ ✅ 已改为 `<settings目录>/gdcore-index/`；
   顺带修复索引 DB 落在目录外（缺尾部分隔符）的问题
4. ~~陈旧检测仅校验完整性~~ ✅ 已加 mtime 比较：词典文件晚于索引目录时自动删旧重建
5. 索引速度：见 [index-performance.md](../index-performance.md)（4 本基准、并行 worker、
   全库估算与优化建议）；新增 `AQUA_FTS_WORKERS`、`AQUA_FTS_CANCEL_MS` 钩子

新钩子：`AQUA_FTS_BUILD`+`AQUA_FTS_WAIT`（建完即打印状态退出）、`AQUA_FTS_SEARCH=<q>`
（打印分组结果与耗时）、`AQUA_DIAG` 输出增加 `FTS ready/total/indexing`、`AQUA_RESOLVE=<url>`
（打印链接解析结果）。

## 第十一次复核（汉典索引慢）

实测汉典（113 MB / 463,404 词条）建立全文索引：339.9 s、单核 CPU 95%、
峰值内存 542 MB、索引体积 1.01 GB、吞吐 1,364 词条/s。
"慢"的主因是大词典本身的单线程文本抽取 + **中断后进度全丢**（真实 profile 里
残留 95.9 MB 的 `*_FTS_x_temp`、无完成索引，用户关应用后重跑）。

本轮改进：
- 索引进度增加「已用 / 预计剩余」（按已完成词典的词条数与实测速率估算）
- 索引进行中关闭主窗口弹出确认（继续建立 / 仍然退出），避免误关丢进度
- 设置页提示补充：大字词典单本可能数分钟、索引体积可达源文件数倍
- 记录完整实测数据到 docs/index-performance.md

### 汉典索引优化结果

实现分片并行建索引（独立 duplicate 实例 + Xapian 多库合并）：
汉典 463,404 词条的建索引时间从 **326.6 s 降到 112.1 s（2.88×）**。
- 自动规则：≥6 万词条时 2–4 片（默认上限 4），`AQUA_FTS_SHARDS` 可覆盖；
- 临时分片库默认 `DB_NO_SYNC`（可重建数据，省 fsync），`AQUA_FTS_NOSYNC=0` 可关闭；
- 内存分片库实验因合并阶段严重换页已放弃；8 分片无提升（I/O 瓶颈）。
小词典保持串行，检索路径不变、结果一致。详见 docs/index-performance.md。

## 第十二次复核（正则 / 模糊查词）

新增单词语法增强（`re:` 正则、`~` 模糊），实现于数据层（DictSource::regexHeadwords、
DictLibrary::regexSearch/fuzzySearch）与 UI（LookupController 分组 chip 页）：
- 正则：按词典枚举词条并匹配；词表缓存到 settings 同目录 `headwords/`（36 本 191 MB），
  首次全库查询约 12.6 s，缓存命中约 2.1 s；支持无效正则提示
- 模糊：基于前后缀探针 + 编辑距离变体（删除/相邻换位/首字母替换/重复字母插入），
  用有界 Damerau-Levenshtein 过滤，按距离/换位/公共前缀/词长排序；
  实测 aple→apple（174 ms）、兴高→高兴（18 ms）、recieve→receive（260 ms）
- UI：`re:^apple`、`~aple` 分组 chip 结果页；搜索框占位提示已更新；中英文翻译同步
- 测试钩子：AQUA_REGEX / AQUA_FUZZY

## 语义搜索可行性研究（2026-12-01）

完成调研并写入 docs/semantic-search.md：
- 现有同义/近义/反义/分类词典（词林 69k、同义词大词典、近义词反义词、现代汉语分类等）
  条目内以 gdlookup 链接列出同组词，可离线抽取成语义关系库 → 推荐第一阶段
- 全文检索 + 同义查询扩展可做轻量"释义级语义检索" → 第二阶段
- 离线向量检索（bge-small-zh ONNX ~95MB / 多语 MiniLM int8 ~113MB + onnxruntime）
  可作为可选模型包 → 第三阶段；fastText 中文 6.7GB 与 OpenHowNet 非商用许可不适合
- 在线/本地 LLM 仅作可选项，不违背离线默认体验

## 第十三次复核（取词浮窗）

修复「取词窗口有边框」并检查整条取词链路：
- 根因：ScanPopup.qml 注释行里用了字面量 `\n`，把紧随其后的 `flags:` 赋值整行吞进注释，
  窗口实际是默认 Qt.Window（带原生标题栏/边框）。改为正常注释换行后
  `Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus`
  生效：原生 rect 480x360、无 WS_CAPTION、WS_EX_TOOLWINDOW（不进任务栏、不抢焦点）
- 视觉：去掉 1px 硬边框，改为两层柔和阴影 + 圆角卡片；头部改用不透明色
  （透明窗口上 Theme.toolbar 半透明会透出桌面）；底部 12px 圆角补块避免内容方角
- 定位：新增 AquaApp::scanPopupPlacement()，按“鼠标所在屏幕”水平居中、18% 高度
  （多显示器正确显示）
- 功能验证（Win32 枚举 + 屏幕截图）：全局热键 Ctrl+Alt+Q、剪贴板划词（应用在后台、
  单 token ≤64 字符）、双击 Ctrl+C 取词、鼠标移出自动隐藏、浮窗置顶且不抢焦点均正常

## 第十四次复核（热键取词浮窗空白）

现象：全局热键唤起取词浮窗时内容区空白/顶部大段留白。
- 根因一：浮窗必须等 ArticleWeb 载入完成后再用 JS 覆盖 `.page` 顶部内边距
  （主窗口 110px → 浮窗 12px），热键路径下存在竞态，载入后仍保留 110px，
  看起来像空白
  → 新增 LookupController::pageHtmlForInset()，在生成 HTML 时直接写入正确
    内边距，浮窗 pageHtml 改为 lookup.pageHtmlForInset(12)，彻底去掉竞态；
    实测热键后 300ms 即显示正确布局
- 根因二：热键直接把整个剪贴板文本当词条提交（长句/多行会产生“未找到”页），
  空剪贴板则弹出欢迎页
  → 热键只接受单个 token（≤64 字符、无空白/换行），否则回退到当前词条；
    openFor() 在没有任何可查词时不弹出浮窗（避免空白卡片）
- 验证：剪贴板单词 → 正常显示词条；句子/空白 → 不弹窗；关闭再热键、连续热键、
  自动隐藏后热键均正常

## 第十五次复核（双击 Ctrl+C 失效 / 取词浮窗“在主窗口打开”）

- 双击 Ctrl+C 失效：低级键盘钩子（WH_KEYBOARD_LL）在本环境收不到事件；
  后台窗口下 GetAsyncKeyState 也读不到按键。改为**剪贴板更新时序**判定：
  应用不在前台时，两次剪贴板更新间隔 < 700ms 视为双击 Ctrl+C 手势，
  实测（两次 Set-Clipboard/两次复制）可稳定弹窗
- “在主窗口打开”按钮不激活主窗口：新增 AquaApp::activateMainWindow()，
  按标题找到主窗口 → showNormal()/show()/raise()/requestActivate()；
  弹窗按钮点击后关闭浮窗并把主窗口提到前台
- 顺带修复：按钮点击区域（浮窗有 14px 阴影边距）、清理调试输出
- 验证：后台应用双击复制 → 浮窗显示词条；点击前进 → 浮窗关闭且主窗口变为前台；
  关闭按钮/自动隐藏正常

## 第十六次复核（取词浮窗首次显示过慢）

实测首次热键打开耗时约 600–800 ms：原生窗口创建 ~180 ms、同步构建文章 HTML（36 本词典
约 1 MB）期间窗口还没显示、WebEngine 首次加载 240–400 ms。

优化：
- 启动后 2.5 s 离屏创建浮窗并加载极小预热页（warmed 状态），WebEngine/窗口提前初始化
- openFor() 改为**先显示窗口再查询**：热键按下即出现浮窗（约几十毫秒），
  期间显示「正在载入…」占位，文章建好后原地替换
- 实测：窗口出现由 ~180 ms 降至即时；内容由 ~600–800 ms 降至约 350–500 ms
- 「正在载入…」已加入翻译

## 第十七次复核（全面检查 2026-12-01）

按 docs/plan-review.md 执行全面检查，完成：
- 构建：build/msvc、build/gdcore 通过；打包 exe 独立运行验证通过
- 测试：ctest 仅 normalize 活跃（dictionary_smoke 仍 Disabled）→ 列入 P1
- 翻译：补齐 18 条，en_US 未完成 0
- 代码：移除取词遗留的低级键盘钩子死代码；双击 Ctrl+C 统一走剪贴板时序判定
- 打包：重新生成 dist 文件夹（367 文件 / 442.5 MB）与 zip（186.1 MB），
  清理 dist 根目录旧布局与测试日志
- 运行数据：36 本/1236 万词条；全文索引 ready 0/36（需用户建立）；headwords 191 MB；
  索引 306 MB
- 计划：P0 发布前收尾、P1 语义索引进度/取词独立状态/测试覆盖/模型包集成、
  P2 在线语义联调与 P3 词典格式，详见 docs/plan-review.md

## 第十八次复核（P1 全部完成）

- P1-1 语义索引进度/取消：progress 属性、设置页取消按钮、取消丢弃临时结果；
  AQUA_SEMANTIC_CANCEL_MS 验证（8000 词 1.5s 取消 → 2.2s 完成退出）
- P1-2 取词独立状态：独立 LookupController（scanLookup），主窗口/浮窗互不影响
- P1-3 headless 冒烟：ctest 新增 startup_smoke（真实 exe + AQUA_DIAG），2 项测试通过
- P1-4 打包语义包：package.ps1 -WithSemanticModel；实测包 582.6 MB（含 140.2 MB 模型）
- P1-5 语义词表：常用词典优先 + 均匀采样；400 词索引 高兴/心情很好/happy 首位均「愉快」
- 翻译：新增「取消」等条目，en_US 未完成 0

## 第十九次复核（P1 验收 + P2 计划细化）

- 验收 P1 全部通过（取消/独立取词/冒烟测试/打包语义包/词表优先词典）
- 新发现：
  1. 在线向量接口 mock 端到端验证通过（200 词索引 + 查询，14 次请求含 Bearer 鉴权）
  2. 真实库 EPWING 样本 `F:/DICT/JAP/.../HONMON.ebz` 未被加载（上游 epwing 已支持，
     需排查扫描/加载路径）
  3. 上游另有 zim/slob/aard 支持，但内置 registry 未注册这些 glob
  4. FTS 结果缺少全局相关度顺序与命中高亮；缓存 191 MB headwords + 306 MB 索引无清理入口
- P2 计划细化为：P2-1 在线语义生产化 → P2-3 缓存/索引管理 → P2-2 FTS 排序高亮 →
  P2-4 EPWING/BGL/ZIM/SLOB 格式扩展

## 第二十次复核（添加词典文件夹卡顿分析）

现象：在设置中“添加文件夹”后界面卡顿。用临时计时探针（已撤除）在真实库上实测：

| 场景 | rescan 总耗时 | UI 事件循环最大卡顿 |
|---|---:|---:|
| 启动扫描（36 本，含汉典 113 MB） | 17–36 ms | — |
| 已有 36 本时，添加含 1 本新词典的文件夹 | 79 ms | 80 ms |
| 已有 36 本时，添加含 20 本新词典的文件夹 | 111 ms | 112 ms |
| 已有 36 本时，添加含 200 本新词典的文件夹 | 2078 ms | 2081 ms |
| 空库时添加 F:\DICT（36 本） | 89 ms | 91 ms |

根因：
1. `DictLibrary::addFolder/removeFolder → rescan()` 同步运行在 UI 线程；rescan 会**重新遍历所有文件夹并重新打开所有词典**
   （`loadHandle → DictFormats::open → gdcore MDict 打开/解析索引`），UI 冻结时长≈rescan 时长。
2. 成本随词典数超线性：36 本约 2.1 ms/本，236 本约 8.7 ms/本；词典较多（>100 本）时，
   每次添加任意文件夹都要重开全部词典 → 秒级卡顿。
3. 卡顿期间无进度/忙碌反馈（QML 无法刷新），模型 `beginResetModel/endResetModel` 在末尾才提交，视图再延后。

优化方案：
- A（低风险，收益大）**增量扫描**：`addFolder` 只扫描新文件夹并 `beginInsertRows` 追加；
  `removeFolder` 只移除对应行；不再重开既有词典。
- B（根治）**异步扫描**：目录遍历 + `loadHandle` 放 QtConcurrent，后台完成后 UI 线程提交模型，
  显示“正在扫描 N 本…”并可取消。
- C（可选）**元数据缓存**：name/format/wordCount 缓存到 settings，先展示列表再后台刷新。
- D 小优化：QDirIterator 跳过资源目录、批量结束一次性 emit。

工期估计：A 0.5 天；B 1–2 天；C 0.5 天。优先 A → B。

## 第二十一次复核（词典扫描异步化，方案 B 已实现）

- `DictLibrary` 新增 `scanning` / `scanStatus` 属性、`rescanAsync()`、`cancelScan()`：
  - 添加/移除文件夹、设置页「重新扫描」均改为后台扫描（QtConcurrent），
    扫描完成在 UI 线程一次性提交模型；扫描期间请求合并（pending）
  - 扫描进度按每 8 本更新（“正在扫描词典 N 本…”），设置页显示进度行并可取消
  - 启动首次扫描仍保持同步（17–36 ms，保证首屏与测试钩子确定性）
- 实测（已有 36 本，UI 中异步添加含 200 本新词典的文件夹）：
  - UI 冻结：**2081 ms → 12 ms**（addFolder 调用本身 11.9 ms）
  - 后台扫描+提交：306 ms（热缓存；冷缓存约 2 s 但不再阻塞 UI）
  - 扫描完成后词典数 236，异步加载的词典查询正常（apple → 4 个 section）
  - 取消扫描（50 ms 后取消）：保留原 36 本、状态“已取消词典扫描”
- 设置页新增“词典扫描”进度行 + 「取消扫描」按钮；新增字符串翻译完成（0 unfinished）

## 第二十二次复核（检查计划，2026-12-01 20:45）

- 构建：build/msvc、build/gdcore 通过；ctest 2 项通过（dictionary_smoke 仍 Disabled）
- 打包：完整包 372 文件/582.6MB、zip 261.8MB，exe 2026-12-01 20:34:03（含异步扫描）
- 工作区干净，en_US 翻译 0 未完成
- P1 与 P0 全部完成；异步扫描（B）已交付（UI 冻结 2081ms→12ms）
- 待办：P2-3 缓存/索引管理、P2-1 在线语义生产化、P2-2 FTS 排序/高亮、
  P2-4 格式扩展（EPWING 未加载 + zim/slob 注册）；可选 A 增量扫描
- 详见 docs/plan-review.md 第 11 节

## 第二十三次复核（P2-1 在线语义生产化）

- RemoteEmbeddingProvider 增加 20s 超时、3 次指数退避重试（仅 429/5xx/网络错误）、
  URL 校验与 HTTP 状态码错误文案（401/403/404/429/5xx）
- SemanticSearch::testConnection() + 设置页「连接测试」按钮，结果显示在 message
- mock 验证：正常 1 次请求成功；500×2 重试后成功（3 次）；401 不重试（1 次）并提示
  鉴权失败；ftp:// 地址立即报错（0 请求）
- 翻译 0 未完成、ctest 2 项通过

## 第二十四次复核（P2 续：缓存管理 + EPWING 调查）

- P2-3 缓存与索引管理完成：设置页显示词表缓存（191.4MB）/全文索引（306.2MB）/语义索引
  占用，支持清理词表缓存与语义索引；实测清理后目录移除、按需重建
- P2-4 EPWING 调查：实现 CATALOGS 入口发现与路径转换，但上游 EB 库 `eb_bind`
  只接受本地 8-bit 路径，非 ASCII 目录（真实样本）仍失败；8.3 短名在 F: 禁用，
  GBK/UTF-8 转换无效 → 记录为上游限制（移至 ASCII 路径可规避）
- ZIM/SLOB 未接入；P2-2 全文排序/高亮未开始

## 第二十五次复核（P2-2 排序完成、P2-4 路径方案）

- P2-2：全文结果页新增「最佳匹配（跨词典）」相关度排序卡片（前 12 条交错合并），
  实测 3 本词典 query=人 排序正确；命中高亮因崩溃暂缓（已回退，待独立 JS 方案）
- P2-4：EPWING 非 ASCII 路径改用 ASCII junction（mklink /J）自动映射，
  路径问题解决；上游 libeb 仍报 EB_ERR_FAIL_READ_TEXT，未能加载真实样本
- 构建/c测试通过；新增截图 docs/screenshots/fts-ranked.png
