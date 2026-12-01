# 在 CLion 中运行与调试

> 文档导航：[索引](README.md) · [路线图](roadmap.md) · [构建](build.md) · [使用](usage.md) · [测试](testing.md) · [决策](decisions.md) · [发布](release.md)

## 1. 前置（本机已就绪）

| 组件 | 本机位置 |
|---|---|
| Visual Studio 2026（MSVC 14.51） | `D:\application\Microsoft Visual Studio\Community2026` |
| CMake 4.4 / Ninja | CLion 自带的也可以用 |
| Qt 6.9.3 msvc2022_64 | `D:\env\Qt6\6.9.3\msvc2022_64`（含 qtwebengine / webenginewidgets / multimedia / core5compat） |

## 2. 打开项目

`File → Open`，选择 `E:\projects\goldendictpp`（`CMakeLists.txt` 所在目录）。
CLion 检测到 `CMakePresets.json` 后会在 **Settings → Build, Execution, Deployment → CMake** 里列出 6 个预设：

| 预设 | 说明 |
|---|---|
| **msvc-release-local** | 内置解析器，走本机 Qt 路径 —— **日常运行/构建选这个** |
| **msvc-debug-local** | 同上，Debug 配置 —— **打断点调试选这个** |
| **gdcore-release-local** | 链接 goldendict-ng 引擎（MDD 图片可用） |
| `msvc-release` / `msvc-debug` / `gdcore-release` | 用环境变量 `QT_ROOT` 指定 Qt，换机器时使用 |

> `-local` 预设来自 `CMakeUserPresets.json`（本机路径，已 gitignore）；
> 不带后缀的预设用 `$env{QT_ROOT}`，需要先 `setx QT_ROOT D:\env\Qt6\6.9.3\msvc2022_64`。

**工具链必须是 Visual Studio（x64），不能是 MinGW。**
若 Toolchains 列表为空：`Settings → Toolchains → +` → Visual Studio → Architecture `x64`。

## 3. 运行

选中预设后，CLion 会自动生成运行配置（Target = `goldendictpp`，工作目录 = 对应构建目录）。
直接 `Run` 即可：

- 构建完成后自动跑 `windeployqt`，Qt 与 vcpkg 的 DLL 都部署在 exe 同目录
- 因此 **CLion 里不需要配置 PATH**，也不需要额外环境变量
- 首次构建约 1–2 分钟（部署 ~300MB），之后增量

## 4. gdcore 配置（可选，先构建上游引擎）

只需做一次：

```powershell
$vc = "third_party/_deps/vcpkg-export/goldendict-ng-vcpkg-export/scripts/buildsystems/vcpkg.cmake"
cmake -S third_party/goldendict-ng -B build-upstream -G Ninja `
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=$vc `
  -DVCPKG_TARGET_TRIPLET=x64-windows -DVCPKG_MANIFEST_MODE=OFF `
  -DCMAKE_PREFIX_PATH=D:/env/Qt6/6.9.3/msvc2022_64
cmake --build build-upstream --target gdcore
```

产出 `build-upstream/gdcore.lib` 后，在 CLion 选 `gdcore-release-local` 预设即可。
细节与排错见 [gdcore-plan.md](gdcore-plan.md)。

## 5. 调试与自测开关

运行配置的 *Environment variables* 里可加：

| 变量 | 作用 |
|---|---|
| `AQUA_DIAG=1` | 扫描词典、打印统计（`dicts= / words= / ERRORS`）后退出 |
| `AQUA_DICTS=F:\DICT` | 追加词典目录（`;` 分隔），会持久化到设置 |
| `AQUA_WORD=苹果` | 启动即查询该词 |
| `AQUA_WORDS=apple,book` + `AQUA_NAV=back` | 依次查询再前进/后退，验证导航栈 |
| `AQUA_SMOKE=1` + `AQUA_SHOT=E:\tmp\shot.png` | 截图后退出（无需人工操作） |
| `AQUA_DUMP_HTML=E:\tmp\dump.html` | 导出当前文章 HTML，排查渲染问题 |

C++ 断点可直接打在 `src/bridge/*`、`src/core/*`、`src/dict/gdcore/*`；
QML 调试默认关闭（Run 配置里勾 "QML debugging" 才启用）。

## 6. 常见问题

| 现象 | 处理 |
|---|---|
| CMake 报 `Could not find Qt6` | 改用 `-local` 预设，或设置 `QT_ROOT` 环境变量后 Reload |
| 运行白屏 / 提示缺 `QtWebEngineProcess.exe` | 部署未完成；重新 Build，或确认工作目录是构建目录 |
| Release 下断点不命中 | 换 `msvc-debug-local`（Release 优化会移动行号） |
| WebEngine 启动即崩（0xC0000409） | 不要给进程加 `--disable-software-rasterizer` |
| 想重置词典/设置 | 删除 `%LOCALAPPDATA%Low\GoldenDictPP\Aqua\settings.ini` |
| 改了 `CMakeLists.txt` | CLion 自动 Reload；异常时 `Tools → CMake → Reset Cache and Reload Project` |

## 7. 命令行等价命令（不用 CLion 时）

```powershell
cmake --preset msvc-release-local        # 配置
cmake --build --preset msvc-release-local # 构建
.\build\msvc\goldendictpp.exe             # 直接运行（无需 PATH）
```
