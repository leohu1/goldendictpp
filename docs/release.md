# 发布与测试（P4）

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

## 5. 已知发布限制

- 无代码签名，SmartScreen 首次运行会提示
- 无自动更新（暂未接发布服务器）；`version.txt` 与 `SHA256SUMS.txt` 可用于手工分发校验
- 安装包（MSI/NSIS）未做，当前为绿色压缩包
- `windeployqt` 会对未使用的 `qtposition_nmea.dll` 报一条缺 `Qt6SerialPort.dll` 的警告，不影响运行
