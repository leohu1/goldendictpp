# 发布与测试（P4）

> 文档导航：[索引](README.md) · [路线图](roadmap.md) · [构建](build.md) · [使用](usage.md) · [测试](testing.md) · [决策](decisions.md) · [发布](release.md)

## 1. 构建发布包

```powershell
# 先生成 build（CLion 或命令行均可）
cmake --preset msvc-release-local     # 或已有的 build/msvc
cmake --build build/msvc

# 打包：install + 引擎 DLL + OpenCC 数据 + version/SHA256，并压缩 zip
pwsh -File scripts/package.ps1

# 只要文件夹（约 800 MB，含 QtWebEngine）
pwsh -File scripts/package.ps1 -SkipZip

# 只重刷运行时文件（不重新 install）
pwsh -File scripts/package.ps1 -SkipInstall -SkipZip
```

产物（**扁平布局**：exe 在根目录，与 plugins/qml/resources 同级）：

```
dist/GoldenDictPP-<version>-win64/
├─ goldendictpp.exe                ← 直接双击即可运行
├─ *.dll                           ← Qt + xapian/opencc/eb 等引擎依赖
├─ opencc/                         ← 简繁转换数据（1.3 MB）
├─ translations/                   ← aqua_en_US.qm + Qt 自带翻译
├─ plugins/ qml/ resources/ …      ← QtWebEngine 与 QML 资源
├─ docs/roadmap.md
├─ README.md / LICENSE
├─ version.txt                     ← 版本 + 构建时间 + 目标平台
└─ SHA256SUMS.txt                  ← exe 与 DLL 校验和
```

打包脚本默认把 CMake 安装到 `bin/` 的内容合并到根目录（`robocopy /MOVE`，目录如
`translations/` 会合并）。如需保留安装器风格的 `bin/` 结构，加 `-Nested`。

发布包体积主要来自 QtWebEngine（`QtWebEngineProcess.exe` + `resources/` + `qtwebengine_locales/`）。

## 2. 翻译流程

界面字符串通过 `qsTr()` 标记（QML + C++）。新增/修改文案后：

```powershell
pwsh -File scripts/update-translations.ps1
```

该脚本会：

1. `lupdate src -ts translations/aqua_en_US.ts -no-obsolete`（扫描 146+ 条字符串）
2. 用 `translations/en_US_map.json` 填充英文（未收录的保留 unfinished，便于在 Linguist 里补）
3. `lrelease` 生成 `build/translations/aqua_en_US.qm`

构建时 CMake 会自动 `lrelease` 并复制到 `bin/translations/`。语言在 **设置 → 外观 → 语言** 切换（`system` / `zh_CN` / `en_US`），保存后**重启生效**。

> 文章正文内的欢迎/提示文案由 C++ 拼装，暂未翻译；词典内容本身不翻译。

## 3. 单元测试

```powershell
cd build/msvc
ctest --output-on-failure
```

当前用例：

| 用例 | 内容 |
|---|---|
| `normalize` | 查询归一化：NFKC 全半角折叠、大小写、英文词形还原（apples/running/stopped/lies/went/children）、OpenCC 简繁互转（汉语↔漢語） |
| `dictionary_smoke` | 需要真实词典样本，默认 `DISABLED`；本地启用方法见 `tests/dicts/dict_test.cpp` |

测试可执行文件 `aqua_normalize_test.exe` 会随构建复制 `opencc.dll` 与 `opencc/` 数据，所以在任何目录运行都能覆盖简繁用例。

## 4. 版本号

- 单一来源：`CMakeLists.txt` 的 `project(GoldenDictPP VERSION x.y.z)`
- 编译期以 `GDPP_VERSION` 注入，关于页显示版本与构建时间（`aqua.buildDate`）
- `scripts/package.ps1` 从 CMakeLists 读取版本生成目录名与 `version.txt`

## 5. 构建与验证（2026-12-01 检查）

- `cmake --install build/msvc --prefix <dir>` 现在**自带引擎运行时**：
  `bin/` 里同时安装 Qt（deploy 脚本）、xapian/opencc/eb 等 gdcore 依赖、
  `opencc/` 简繁数据与 `translations/`，安装树可直接运行（已验证 QUERY/GUI 冒烟）。
- 三种配置均可构建：`msvc-release`（gdcore）、`gdcore-release`、
  `builtin-release`（`-DGDPP_WITH_GDCCORE=OFF`，仅内置解析器）。
- `GDPP_DEPLOY_RUNTIME=OFF` 时 ctest 通过 `ENVIRONMENT_MODIFICATION` 注入 Qt bin
  路径，无需 windeployqt 也能跑测试。
- 干净构建（全新 build 目录）：0 编译/链接/CMake 告警；ctest 通过。
- windeployqt 会为未使用的 `qtposition_nmea` 打印缺 `Qt6SerialPort` 的依赖扫描告警；
  该插件已通过 `--skip-plugin-types position` 排除（不部署），告警本身无害。

> 升级提示：全文索引目录从 `Aqua/gdcore-index<hash>_FTS_x`（旧路径，散落）改为
> `Aqua/gdcore-index/<hash>_FTS_x`。升级后旧索引不会被识别，需重新点一次
> 「建立全文索引」（已完成/未完成的词典会自动补齐）。

### CLion 构建配置（重要）

CLion 默认可能选中自带的 **MinGW** 工具链，而本项目使用 **MSVC 版 Qt**
（`msvc2022_64`）。两者混用会在编译期出现大量无关错误（例如
`c++.exe` 编译 MSVC Qt 头文件、`-Woverflow`、限定定义报错），链接也必然失败。

正确配置：

1. `Settings → Build, Execution, Deployment → Toolchains`：
   添加/选择 **Visual Studio**（本机为 `D:\application\Microsoft Visual Studio\Community2026`），
   并移到列表第一位（设为默认）。
2. 切换工具链后 **必须重置 CMake 缓存**：`Tools → CMake → Reset CMake Cache and Reload`，
   或直接删除 `build/gdcore`（CLion 的预设构建目录），再重新加载 CMake 项目。
3. 选择预设 `gdcore-release-local`（或 `msvc-release-local`）构建。

命令行等价方式（x64 Native Tools / Developer PowerShell）：

```powershell
cmake --preset gdcore-release-local
cmake --build build/gdcore
```

> CMakeLists 里已加工具链检查：若用非 MSVC 编译器链接 MSVC 版 Qt，配置阶段会直接
> 报错并提示切换 Visual Studio 工具链，而不是等到编译中途才失败。

## 6. 已知发布限制

- 无代码签名，SmartScreen 首次运行会提示
- 无自动更新（暂未接发布服务器）；`version.txt` 与 `SHA256SUMS.txt` 可用于手工分发校验
- 安装包（MSI/NSIS）未做，当前为绿色压缩包
- `windeployqt` 会对未使用的 `qtposition_nmea.dll` 报一条缺 `Qt6SerialPort.dll` 的警告，不影响运行

## 7. 0.3.0 发布说明（2026-12-01 复核）

### 新增功能（相对 0.2.x）
- 单词语法增强：`re:<正则>` 正则查词、`~<单词>` 模糊查词（含词表缓存与排序）
- 语义搜索（可选包）：`sem:<一句话或词>`；离线多语 MiniLM ONNX（约 130 MB，
  含 ONNX Runtime），或设置里配置 OpenAI 兼容 `/embeddings` 在线接口
- 取词浮窗完善：无原生边框、多屏定位、热键/剪贴板/双击 Ctrl+C、自动隐藏、
  首次显示预热（即时出现）、"在主窗口打开"激活主窗口
- i18n 完整：en_US 翻译 0 条未完成

### 可选语义模型包
默认 zip **不含**模型；两种方式：
```powershell
# 方式一：单独下载到安装目录
pwsh -File scripts/download-semantic-model.ps1 -TargetDir "<安装目录>/semantic"

# 方式二：打包时直接集成（包体积 +~140 MB）
pwsh -File scripts/package.ps1 -WithSemanticModel
```
或在设置 → 语义 中选择模型目录并建立索引（6 万词约 10–15 分钟，CPU）。
未安装时 `sem:` 查询会提示不可用，其余功能不受影响。

### 发布包校验（2026-12-01 完整包）
- 文件夹：`dist/GoldenDictPP-0.3.0-win64`（**372 文件 / 582.6 MB**，含 `semantic/`）
- zip：`dist/GoldenDictPP-0.3.0-win64.zip`（**261.7 MB**）
- zip SHA256：`644C17CDDB4DF202B9F905021E00B2C4C64FBCF089BEEAB07684A1286A1FB102`
- 含 `version.txt` / `SHA256SUMS.txt` / LICENSE / README / docs；exe 可独立启动
- **已集成语义模型**（112.8 MB ONNX + 11 MB ONNX Runtime），开箱即用；
  词典数据不包含在包内
- 打包脚本修复：扁平化后把安装布局的 `qt.conf`（Prefix = ..）改成 `Prefix = .`，
  否则 Qt 插件指向包外、程序启动即崩溃

验证（打包后的 exe）：
```powershell
# 查询
$env:AQUA_QUERY="apple"; .\goldendictpp.exe
# 语义（隔离设置指向词典目录，首次建 100 词索引）
$env:AQUA_SETTINGS="<某 ini>"; $env:AQUA_SEMANTIC_MAX="100";
$env:AQUA_SEMANTIC_BUILD="1"; $env:AQUA_SEMANTIC_QUERY="高兴"; .\goldendictpp.exe
```
两者均退出码 0，查询返回 5 本词典、语义建库+查询通过。

## 8. GitHub 发布流程

```powershell
# 1) 首次推送
git remote add origin https://github.com/<user>/<repo>.git
git push -u origin main
git push origin v0.3.0        # 本地已创建的注解标签

# 2) 生成完整发布包（含语义模型）
pwsh -File scripts/package.ps1 -WithSemanticModel

# 3) 在 GitHub Releases 上传 dist/GoldenDictPP-0.3.0-win64.zip，
#    Release notes 可直接引用 CHANGELOG.md，并附 SHA256：
Get-FileHash dist/GoldenDictPP-0.3.0-win64.zip -Algorithm SHA256
```

注意：`build/`、`dist/`、`third_party/`、`*.log` 等已在 `.gitignore` 中，
仓库不包含构建产物与上游引擎源码；发布包由本机或 CI 构建后上传。
