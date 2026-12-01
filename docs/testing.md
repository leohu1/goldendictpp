# 测试与无头自测

## 1. ctest

```powershell
cmake --build build/msvc
ctest --test-dir build/msvc --output-on-failure
```

| 测试 | 内容 | 状态 |
|---|---|---|
| `normalize` | NFKC/大小写/词形还原/简繁互转（12 条断言） | 通过 |
| `startup_smoke` | 真实 exe + 隔离 settings + `AQUA_DIAG`，匹配 `DIAG dicts=N` | 通过 |
| `dictionary_smoke` | 内置解析器词典冒烟（需 `tests/dicts` 样本） | 默认 DISABLED |

GitHub Actions `windows-build` 使用源码精简模式（`GDPP_WITH_GDCCORE=OFF`）构建并跑
`normalize` + `startup_smoke`。

## 2. 启动类钩子

| 环境变量 | 用途 |
|---|---|
| `AQUA_SETTINGS=<ini>` | 使用隔离的设置文件（索引/缓存目录跟随该文件所在目录） |
| `AQUA_DICTS=path1;path2` | 追加词典目录（会持久化，测试后请恢复） |
| `AQUA_DIAG=1` | 打印词典统计（本数/词条/分组/顺序/FTS 就绪数）后退出 |
| `AQUA_PATHS=1` | 打印激活分组、分组成员、词典路径 |
| `AQUA_THEME=light\|dark` | 指定主题 |
| `AQUA_LANG=zh_CN\|en_US\|system` | 指定语言 |
| `AQUA_LOG=<file>` | QML/引擎日志写入文件（`AQUA-*` 行） |

## 3. 查询/检索钩子

| 环境变量 | 用途 |
|---|---|
| `AQUA_QUERY=<词>` | 直接跑查询（不启动 WebEngine），打印 section 数/HTML 大小/词典名 |
| `AQUA_SUGGEST=<前缀>` | 打印建议排序结果 |
| `AQUA_RESOLVE=<url>` | 链接解析（gdlookup/entry/相对/外链等） |
| `AQUA_REGEX=<pattern>` | 正则查词（`re:`）计时与结果 |
| `AQUA_FUZZY=<word>` | 模糊查词（`~`）计时与结果 |
| `AQUA_FTS_BUILD=1` + `AQUA_FTS_WAIT=1` | 建立全文索引并等待完成 |
| `AQUA_FTS_SEARCH=<词>` | 全文检索结果（按词典分组） |
| `AQUA_SEMANTIC_DIR=<dir>` | 语义模型目录 |
| `AQUA_SEMANTIC_MAX=<N>` | 语义索引词表上限（测试用小值） |
| `AQUA_SEMANTIC_BUILD=1` + `AQUA_SEMANTIC_QUERY=<词>` | 建立语义索引并查询 |
| `AQUA_SEMANTIC_CANCEL_MS=<ms>` | 建索引中途取消（验证取消路径） |
| `AQUA_SEMANTIC_PROVIDER=online` + `_ENDPOINT/_PASSWORD` | 在线向量接口（OpenAI 兼容） |
| `AQUA_SEMANTIC_TEST=1` | 连接测试（打印成功/失败原因） |
| `AQUA_CACHE_INFO=1` + `AQUA_CLEAR_CACHE=1` | 打印/清理词表缓存与语义索引 |

## 4. 界面/取词钩子

| 环境变量 | 用途 |
|---|---|
| `AQUA_SMOKE=1` + `AQUA_SHOT=<png>` | 启动 → 截图 → 退出（CI 截图冒烟） |
| `AQUA_SHOT_WINDOW="Aqua 设置"` / `"Aqua 取词"` | 截指定窗口 |
| `AQUA_SHOT_PAGE=appearance\|dicts\|scan\|semantic\|shortcuts\|about` | 设置窗口直接打开某页 |
| `AQUA_WORD=<词>` + `AQUA_MODE=0\|1\|2` | 启动即查询 / 全文 / 翻译页 |
| `AQUA_CLICK_LINK=<href 前缀>` | 页面加载后 JS 点击首个匹配链接（导航测试） |
| `AQUA_DRAG_DEBUG=1` | 词典 Chip 拖拽落点调试 |
| `AQUA_HOTKEY=<组合>` | 设置全局取词热键 |
| `AQUA_DOUBLE_COPY=1` | 开启双击 Ctrl+C 取词检测 |
| `AQUA_TEST_ADD_FOLDER=<path>` | 添加文件夹并等待后台扫描完成 |
| `AQUA_TEST_ADD_FOLDER_UI=<path>` | UI 场景添加文件夹并测量事件循环最大卡顿 |
| `AQUA_TEST_CANCEL_SCAN_MS=<ms>` | 添加文件夹后取消后台扫描 |
| `AQUA_TEST_ADD_FOLDER_QUERY=<词>` | 扫描完成后立即查询（验证后台加载的词典可用） |
| `AQUA_XLATE=<文本>` | 翻译页渲染 |
| `AQUA_PLAY_WORD=<词>` / `AQUA_TEST_TONE=1` / `AQUA_AUDIO_DEBUG=1` | 发音/音频诊断 |
| `AQUA_FAV=<词>` / `AQUA_EXPORT=history\|favorites` / `AQUA_PAGE=favorites\|history` | 生词本/历史/导出/启动页 |

## 5. 典型自测流程

```powershell
# 1) 词典统计
$env:AQUA_DIAG="1"; .\build\msvc\goldendictpp.exe

# 2) 查询 + 页面导出（隔离设置，避免污染真实配置）
$env:AQUA_SETTINGS="build\fts.ini"; $env:AQUA_WORD="apple"
$env:AQUA_DUMP_HTML="build\page.html"; .\build\msvc\goldendictpp.exe

# 3) 截图冒烟
$env:AQUA_SMOKE="1"; $env:AQUA_SHOT="build\shot.png"; $env:AQUA_THEME="light"
.\build\msvc\goldendictpp.exe

# 4) 建索引后全文检索
$env:AQUA_FTS_BUILD="1"; $env:AQUA_FTS_WAIT="1"; .\build\msvc\goldendictpp.exe
$env:AQUA_FTS_SEARCH="人"; .\build\msvc\goldendictpp.exe

# 5) 语义（可选模型）
$env:AQUA_SEMANTIC_DIR="build\semantic-pkg"; $env:AQUA_SEMANTIC_MAX="400"
$env:AQUA_SEMANTIC_BUILD="1"; $env:AQUA_SEMANTIC_QUERY="高兴"
.\build\msvc\goldendictpp.exe
```

注意：`AQUA_DICTS`、`AQUA_SETTINGS`、`AQUA_SEMANTIC_*` 会写入设置或索引目录。
测试建议统一用隔离 INI（如 `build\fts.ini`），并在结束后清理 `build\headwords/`、
`build\semantic/` 等测试目录。
