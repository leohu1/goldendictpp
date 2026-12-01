# gdcore 引入方案（goldendict-ng 编译为静态库）

> 文档导航：[索引](README.md) · [路线图](roadmap.md) · [构建](build.md) · [使用](usage.md) · [测试](testing.md) · [决策](decisions.md) · [发布](release.md)

状态：**可行性已验证，尚未开始编译**（本轮只完成取源与依赖盘点）。分支参考 `third_party/goldendict-ng`（稀疏检出 `src/`，3.2 MB）。

## 1. 源码结构（实测）

```
src/dict/     66 个文件 —— 格式实现（mdx/stardict/dsl/xdxf/dictd/bgl/epwing/zim/slob/sdict/mediawiki…）
src/common/   28 个文件 —— 公共设施（utf8、morphology、dsl_details、iconv、zlib 包装等）
```

## 2. 第三方依赖（实测头文件引用）

| 依赖 | 出现在 | 说明 |
|---|---|---|
| `zlib.h` | stardict.cc、bgl.cc（及 common） | 已有：Qt 自带 `QtZlib`，可复用 |
| `hunspell/hunspell.hxx` | hunspell.cc（词形还原） | 需 vcpkg 安装，可先关闭 |
| `iconv.hh` | common/iconv.hh（GNU libiconv） | Windows 上需 libiconv 或替换为 Qt `QStringConverter`（建议改） |
| xapian / lzma / bzlib / zim / libdeflate / utf8proc | 未在 `src/dict` 直接出现 | 由 `fulltextsearch`、`zim.cc`/`slob.cc` 的 `#ifdef` 分支控制；**可按需裁剪** |

## 3. UI 耦合（实测）

- `src/dict` 中仅 `loaddictionaries.cc` 依赖 Qt Widgets（`QWidget/QMessageBox`）——它是"扫描并构建词典列表"的胶水层，**可排除**，由我们的 `DictLibrary` 替代。
- 其余 `dict/*` 只依赖 Qt Core/Gui（`QPainter`、`QSvgRenderer`、`QXmlStreamReader` 等），与 Widgets 无关，适合做成库。
- `mdx.cc` 只用 Qt 容器 + zlib，无外部重依赖。

## 4. 依赖获取方式

goldendict-ng 自带 vcpkg-export（GitHub Release `vcpkg_260930_*.zip`，CMake 里 `FetchContent` 自动下载），包含 xapian/hunspell/zlib 等预编译包——比自行引导 vcpkg 快得多。两种路径：

- **A（推荐，快）**：借用它的 `vcpkg-export` 作为工具链，仅构建我们自己的 `gdcore` 目标。
- **B（干净，慢）**：自建 vcpkg + `vcpkg install xapian hunspell libiconv`（约 30-60 分钟编译）。

## 5. gdcore 目标草案（CMake）

```cmake
# third_party/goldendict-ng/CMakeLists.gdcore.cmake（新增，不改上游文件）
set(GD_SRC ${CMAKE_CURRENT_LIST_DIR}/src)
add_library(gdcore STATIC
  ${GD_SRC}/dict/mdx.cc        ${GD_SRC}/dict/mdictparser.cc
  ${GD_SRC}/dict/stardict.cc   ${GD_SRC}/dict/btreeidx.cc
  ${GD_SRC}/dict/chunkedstorage.cc
  ${GD_SRC}/dict/dsl.cc        ${GD_SRC}/dict/dsl_details.cc
  ${GD_SRC}/dict/xdxf.cc       ${GD_SRC}/dict/xdxf2html.cc
  ${GD_SRC}/dict/dictdfiles.cc
  ${GD_SRC}/dict/bgl.cc ${GD_SRC}/dict/bgl_babylon.cc
  ${GD_SRC}/dict/sdict.cc ${GD_SRC}/dict/dictionary.cc
  # common 子集：utf8/zlib 包装/synonyms 等（按编译报错逐步补）
)
target_include_directories(gdcore PUBLIC ${GD_SRC} ${GD_SRC}/common)
target_link_libraries(gdcore PUBLIC Qt6::Core Qt6::Gui Qt6::Network ZLIB::ZLIB)
# 排除：loaddictionaries.cc（依赖 Widgets）、zim/slob/epwing（外部库）、hunspell（可选）
```

适配层：新增 `src/dict/gdcore/gdcore_source.h`，实现我们的 `DictSource` 接口，内部调用
`Mdx::Mdx(...)` / `Stardict::Stardict(...)` 的 `findHeadwords` + `getArticle`，把返回 HTML 直接送入
现有 `ArticleHtml` 渲染管线。

## 6. 下一步（按顺序，每步可独立验收）

1. 下载 vcpkg-export（约 150 MB），配置 `CMAKE_TOOLCHAIN_FILE`。
2. 建立 `gdcore` 目标并编译 **mdx + stardict + dsl + xdxf + dictd** 五个格式子集，跑通单元验证（对 F:\DICT 抽样 3 本词典取词比对）。
3. 接入 `formatregistry.cpp`：优先用 gdcore，失败时回退现有自研解析器（双轨并存，可灰度）。
4. 待 P1 的 MDD 资源：gdcore 的 `mdx.cc` 已实现 MDD 取资源，接入后图片/发音可一并解决。
5. 之后再考虑 Xapian 全文与 zim/epwing（依赖更大，单独评估）。

## 7. 风险

- goldendict-ng 以 GPLv3 发布：引入后本项目也需 GPLv3 兼容（当前尚无 LICENSE 文件，需表态）。
- vcpkg-export 与我们的 Qt 6.9.3 / MSVC 2026 组合未经上游验证，可能出现 ABI 或 zlib 符号冲突（Qt 的 zlib 是 `z_` 前缀，可避免冲突）。
- 上游 `dict/*` 与 `config.hh`/`global` 单例耦合较深，裁剪时需补桩（`initializing.hh` 等）。

> 本轮取源：goldendict-ng@da2ad28（稀疏检出 src/）；third_party/ 已加入 .gitignore，可用同命令复原。

## 8. 本轮实测进展（vcpkg-export 已就绪）

- 下载并解压 `goldendict-ng-vcpkg-export`（162.9 MB）到 `third_party/_deps/`；工具链：
  `third_party/_deps/vcpkg-export/goldendict-ng-vcpkg-export/scripts/buildsystems/vcpkg.cmake`
- 预装库远超预期：**xapian / zim / opencc / hunspell / lzo2 / lzma / bz2 / marisa / iconv / zstd / zlib(z.lib)** ——
  意味着 gdcore 路线可顺带解决 LZO 压缩 MDX、EPWING 之外的大部分格式。
- 已建试验工程 `third_party/_deps/gdcore/CMakeLists.txt`（mdx+stardict+dsl+xdxf+dictd 子集）。
- 首次配置失败点：源码清单不全——dict 层依赖 `ufile/dictzip/indexedzip/headwordscache/audiolink/ftshelpers/config/globalbroadcaster/langcoder/folding/text/utils/htmlescape/wildcard/filetype` 等 core 文件，
  需将 `src/*.cc`（除 ui/、delegate、mainwindow、article_maker 相关 UI 文件外）整体纳入 gdcore。

### 下一轮的具体动作
1. 把 gdcore 源清单扩到"core 全集"（约 40 个 .cc），用 glob + 排除列表维护。
2. 补 `config.hh` 依赖（配置单例）——可能需要最小桩实现。
3. 目标：先让 gdcore 编译通过，再写 `gdcore_source.h` 适配 DictSource。

## 9. 第二轮编译实测（core 全集 glob）

- 配置通过；编译到 **26/52** 后中断，错误分四类：
  1. UI 耦合：`keyboardstate.cc`/`tiff.cc`/`main.cc` 引 `QApplication`/`mainwindow.hh`；`common/utils.hh` 引 `QWidget`
  2. 生成头：`initializing.hh` 引 `ui_initializing.h`（Qt Designer 生成）
  3. WebEngine：`weburlrequestinterceptor.hh` 引 `QWebEngineUrlRequestInterceptor`
  4. 文件名遮蔽：仓库根的 `version` 文件被 C++20 的 `#include <version>` 命中 → C2059
- 结论：**排除法不可行**（牵一发动全身），改用「显式白名单 + 链接 Qt6::Widgets」；
  `utils.hh` 类 core 工具依赖 QWidget，因此 gdcore 需链 Widgets（仍不含 UI 代码）。
- 试验工程已归档到 `cmake/gdcore/CMakeLists.txt`（可复用，不被 .gitignore 忽略）。

### 下一步（第三轮）
1. 改为白名单：只列 `dict/*.cc` + 明确验证过无 UI 依赖的 core 文件（ufile/dictzip/indexedzip/folding/text/htmlescape/langcoder/globalbroadcaster/config…）。
2. 链接 Qt6::Widgets + 去掉 `GD_ROOT` 于 include dirs（已做，避免 `version` 遮蔽）。
3. 每加一个文件即编译一次，逐步收敛；目标产出 `libgdcore.a`。

## 10. 第三轮：上游整包构建成功，gdcore.lib 已产出（里程碑）

- 用上游 CMakeLists + vcpkg-export 工具链整包构建成功：**233/233**，产物 `goldendict.exe`（4.8MB）+ `eb.dll`。
- 为跑通构建补齐的上游检出面：`cmake/`、`thirdparty/`（含 `eb` 子模块）、`icons/`、`locale/`；
  Qt 侧补装 `qt5compat`、`qtmultimedia` 两个模块。
- 上游不产出独立词典静态库——词典实现（49 个 `.obj`）直接链接进 exe；
  已用 `lib.exe` 从对象文件打包出 **`gdcore.lib`（2.0 MB）**，含 mdx/stardict/dsl/xdxf/dictd/bgl/aard/lsd 等实现。
- 下轮：写 `gdcore_source.h` 适配 `DictSource`，链接 gdcore.lib + eb + vcpkg 依赖做最小取词测试。

## 11. 适配层接口确认

上游为**工厂模式**，而非单词典类：
`Mdx::makeDictionaries(vector<string> fileNames, string indicesDir, Dictionary::Initializing&)`
返回 `vector<sptr<Dictionary::Class>>`（stardict.cc 同款）。

适配层 `gdcore_source.h` 因此：批量把某个文件夹的全部 .mdx 交给 makeDictionaries，
拿到 `Dictionary::Class` 列表后逐个包装为我们的 `DictSource`：
`findHeadwords`（含 WordMatchMode: Prefix/Suffix/MultiWord）→ 查词，
`getArticle` → HTML。词典命名需读取上游 `Dictionary::Class` 的接口（dictionary.hh）确认。

## 12. 链接测试受阻点（本轮结论）

`gdcore_link_test` 目标已建：链 `gdcore.lib`+`eb`+vcpkg 库+Qt（含 Widgets），
但编译仍卡 `initializing.hh -> ui_initializing.h`（Designer 生成头），
未包含在 autogen include 路径中。

### 下一轮首步（明确修法）
上游 CMake 中该头来自 `initializing.cc` 的 AUTOUIC；给测试目标加
`target_include_directories(... /goldendict_autogen/UI2XXXX/include)`，
或更稳：测试 cpp 不含 `initializing.hh`，改为自写 5 行的
`Dictionary::Initializing` 空实现桩（该类仅是回调接口）。
后者零依赖、一编即过。

## 13. 关键结论：obj 打包路线不可行，改为在上游 CMake 内建 gdcore 目标

链接测试逐轮补符号，暴露了真实依赖闭包：
`dict/*` → `common/*` → `LangCoder`/`Language`/`config` → `audiolink`/`ftshelpers`/`tiff`/`moc` → …，
最终等价于"整个 goldendict 可执行文件除 main.cc 外的全部对象"（139 个 obj）。

因此：
1. **放弃 lib.exe 打包**（手工维护符号闭包不可持续）。
2. 正确做法：在 `third_party/goldendict-ng/CMakeLists.txt` 内新增
   `add_library(gdcore STATIC <与 goldendict 相同源文件列表>)`，复用上游的 AUTOMOC/AUTOUIC/依赖，
   再让主项目 `add_subdirectory` 引入；或直接将上游作为 submodule 且用其 `goldendictlib` 目标。
3. 已确认上游整包可构建（233/233），说明依赖与工具链问题已经全部解决，剩下的纯是 CMake 目标组织问题。

## 14. 里程碑：gdcore 链路打通 ✅

- 链接测试成功运行：`Mdx::makeDictionaries` 加载 F:\DICT 的 MDX（事物异名录，6266 词条），
  构建 78 个 key block 树，返回 Dictionary::Class。
- 跑通所需配置（已沉淀在 upstream CMakeLists 末尾的 `gdcore_link_test` 目标中）：
  链 `gdcore`（66.5MB 静态库）+ Qt（Core/Gui/Widgets/Xml/Network/Concurrent/Svg/Multimedia）
  + vcpkg `installed/x64-windows` include；运行期需 `installed/x64-windows/bin` 与
  `goldendict` 目录在 PATH（DLL）。
- 测试程序必须先构造 `QCoreApplication`（上游依赖 Qt 单例）。

### 下一轮
1. 写 `gdcore_source.h` 适配层（工厂批量接管文件夹 → Dictionary::Class → DictSource）。
2. `formatregistry` 双轨灰度：gdcore 优先、自研回退，AQUA_DIAG 对拍 F:\DICT。
3. 运行期 DLL 随 windeployqt 自动部署，无需手动 PATH。

## 15. 适配层进展（WIP）

`src/dict/gdcore/gdcore_source.{h,cpp}` 已写好并接入上游构建目标 `gdcore_adapter_test`：
- `GdcoreSource : DictSource` 包装 `Dictionary::Class`：`prefixMatch` + `getAllMatches`
  + `getArticle` + `getFullData` 已按上游真实签名实现（`WordMatch::word` 为 `std::u32string`，
  用 `QString::fromStdU32String` 转换；文章数据用 `getFullData()`）。
- `makeGdcoreSources()` 目前只启用 **Mdx::makeDictionaries**（P1 目标）；其余格式工厂签名各异待对齐。
- 剩余 1 处编译问题：`Dictionary::Class::getName()/getDescription()` 的返回类型判断
  （QString vs std::string 的转换在 MSVC 下报 C2446/C2664 自相矛盾，需直接看头文件声明确认）。

## 16. 计划复核（对照实际进展重排）

### 已完成（可交付）
| 项 | 证据 |
|---|---|
| 自研 5 格式引擎 | F:\DICT 41 本词典加载、297,018 词条、0 错误 |
| QML 壳 + 玻璃材质 + 无边框 | 深浅色截图 + 像素校验 |
| 设置窗口五页 + 词典管理 | 截图 + FolderDialog URL 归一化修复 |
| 取词浮窗 + 剪贴板划词 | 实现 + 截图 |
| 打包部署（windeployqt / dist） | 无 PATH 运行通过 |
| GPLv3 合规 | LICENSE + README |
| **上游 goldendict-ng 可构建** | 233/233，产出 goldendict.exe + gdcore.lib(66.5MB) |
| **上游引擎可加载真实词典** | link test：事物异名录 6266 词条 |

### 待完成（按价值/风险重排）
1. **P0 适配层收尾**（半天）：确认 `Dictionary::Class::getName()/getDescription()` 返回类型 → `adapter_test` 跑通"苹果"取词 → 这是 P1 三项（MDX 增强/MDD 资源/EPWING）的前置。
2. **P1 gdcore 接入主程序**：`formatregistry` 双轨（gdcore 优先、自研回退）；CMake 引入 gdcore.lib + vcpkg 路径 + DLL 部署；`AQUA_DIAG` 对拍 35 本 MDX。
3. **P1 MDD 图片/发音**：gdcore 已实现 resource 请求，接入后通过自定义 URL scheme 输出到 WebEngine。
4. **P1 历史导航 + 持久化**：与 gdcore 无关，可并行（工作量小，1 天内）。
5. **P2 全文搜索/翻译模式**：gdcore 自带 xapian 全文（`getSearchResults`），接入成本低于自研。
6. **P2 全局热键**：`RegisterHotKey` + 剪贴板监听已有。
7. **P3 EPWING/BGL/ZIM/LZO/MDX3**：gdcore 全部支持，接入后顺带获得；优先级取决于你是否有对应词典需求。
8. **P3 i18n / a11y / 快捷键可编辑**：打磨项。

### 与原计划的偏差与修正
- 原计划"引入 gdcore 静态库"已证明需用上游构建系统产出（obj 打包不可行），并已完成 66.5MB 库 + 加载验证。
- 原计划"QtWebEngine 渲染 gdlookup://"目前用自研 HTML 管线；接入 gdcore 后可切换为上游 `ArticleMaker` 输出（保留现有 CSS 注入）。
- 原 M3/M4/M5 的缺口不变，但 MDD/EPWING 等格式能力可由 gdcore 一次性覆盖，自研解析器降级为回退路径。

## 17. 第 30 轮进展（P0/P1/P2 连续交付）

| 事项 | 状态 | 证据 |
|---|---|---|
| P0 适配层取词 | ✅ | `天`→3 命中、`花`→3 命中（antialias 崩溃根因=GlobalBroadcaster 配置未初始化） |
| P1 主程序接入 | ✅ | `-DGDPP_WITH_GDCCORE=ON`；F:\DICT 36 本 / 1236 万词条 / 0 错误（内置解析器 35 本 / 29.7 万） |
| P1 MDD 资源 | ✅ | `bres://` scheme + data URI 内联；牛津高阶样式/发音图标正常 |
| P1 历史导航+持久化 | ✅ | back/forward 栈、Alt+←/→、settings.ini 持久化（实测 apple→book→back） |
| P2 全局热键 | ✅ | Ctrl+Alt+Q（Ctrl+Alt+D 被系统占用），实测剪贴板词进入查询 |
| P2 全文搜索/翻译 | ⬜ | 上游 xapian 可复用，待接线 |
| P3 EPWING/BGL/ZIM | ⬜ | 上游已支持（eb 子模块已编入），待格式工厂对接 |

## 18. 统计口径更正

早期 `dicts=75 / 2472 万` 系重复计数：`AQUA_DICTS` 与持久化配置同时指向 F:\DICT，扫描器未去重。
清理后准确数据（同一 F:\DICT，36 个 mdx）：

| 引擎 | 词典数 | 词条数 | 错误 |
|---|---|---|---|
| 内置解析器 | 35 | 297,000 | 0 |
| **gdcore** | **36** | **12,361,403** | 0 |

## 19. 格式接线（P3 部分）

已接上游工厂：`Mdx` / `Bgl` / `Epwing` / `Xdxf` / `DictdFiles` / `Sdict`，
并在 `formatregistry` 中登记 `*.bgl` / `*.ebz` / `*.eb` / `*.sdict`（仅 gdcore 构建）。
需要补的两个 include 路径：`thirdparty`（eb/eb.h）与 `src/dict/utils`（dictfile.hh）。

**已知限制**：`HONMON.ebz`（压缩 EPWING 包）上游工厂未返回词典对象，
需先解包成 eb 目录（`ebzip`/`book` 结构）后再加载；当前会提示"不支持的词典格式"。 
