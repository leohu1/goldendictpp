# 构建与部署

Windows 10/11 · MSVC 2022/2026 · CMake ≥ 3.22 · Ninja · Qt 6.9.3（MSVC 2022 64-bit）。

## 1. 依赖

Qt 模块：`qtbase`、`qtdeclarative`、`qtshadertools`、`qtimageformats`、`qtwebengine`、
`qtwebchannel`、`qtpositioning`、`qtsvg`；启用 gdcore 时还需 `qt5compat`、`qtmultimedia`。

```powershell
python .tools/aqt.py install-qt windows desktop 6.9.3 win64_msvc2022_64 -O D:\env\Qt6 ^
  -m qtshadertools qtimageformats qtwebengine qtwebchannel qtpositioning
```

## 2. 两种构建模式

### 2.1 源码精简模式（克隆即可构建，CI 默认）

仓库不包含 `third_party/`（goldendict-ng 源码 + vcpkg 导出）与 `build-upstream/`，
默认只能构建内置解析器配置：

```powershell
cmake --preset builtin-release       # 等价 -DGDPP_WITH_GDCCORE=OFF
cmake --build build/builtin
```

UI/设置/取词/翻译/正则/模糊/语义等全部可用；内置 MDX 解析器不完整（见 D1）。

### 2.2 完整模式（含 gdcore 引擎）

1. 按 [gdcore-plan.md](gdcore-plan.md) 准备 `third_party/goldendict-ng`，
   编译产出 `build-upstream/gdcore.lib`；
2. 配置时开启引擎（存在 `gdcore.lib` 时预设会自动 ON）：

```powershell
cmake --preset msvc-release          # 自动 GDPP_WITH_GDCCORE=ON
cmake --build build/msvc
```

手动命令（含 MSVC 环境）：

```powershell
cmd /c 'call "…\vcvars64.bat" && cmake -S . -B build\msvc -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:\env\Qt6\6.9.3\msvc2022_64 ^
  && cmake --build build\msvc'
```

预设：`msvc-release`（日常）、`msvc-debug`（调试）、`builtin-release`（对照）、
`msvc-release-local` / `gdcore-release-local`（CLion，见 [clion.md](clion.md)）。

## 3. 运行时部署

- `GDPP_DEPLOY_RUNTIME=ON`（默认）：每次构建后 `windeployqt` 把 Qt 运行时/插件/QML/
  WebEngine 资源拷到 exe 旁，`build/msvc/goldendictpp.exe` 可直接双击运行；
  首次约 300 MB，之后增量。关闭：`-DGDPP_DEPLOY_RUNTIME=OFF`。
- install 目录：`cmake --install build/msvc --prefix dist`（保留 `bin/` 布局）。
- 发布 zip：使用 [release.md](release.md) 的 `scripts/package.ps1`（会扁平化并修正
  `qt.conf`，见 D13）。

## 4. 测试

```powershell
ctest --test-dir build/msvc --output-on-failure
```

测试与无头钩子见 [testing.md](testing.md)。

## 5. CLion

仓库自带 `CMakePresets.json`，推荐 `msvc-release-local`；必须使用 Visual Studio 工具链
（MSVC）与 MSVC 版 Qt，若检测到 MinGW/其他编译器 + MSVC Qt，CMake 会报错提示。
详见 [clion.md](clion.md)。

## 6. 常见问题

| 现象 | 处理 |
|---|---|
| `gdcore.lib` 未找到 | 先按 [gdcore-plan.md](gdcore-plan.md) 编译上游；或改用 `builtin-release` |
| 启动崩溃 `0xC0000005`（改头文件后） | 清理构建目录后全量重建（增量构建 moc 残留） |
| 打包后启动崩溃/白屏 | 检查包内 `qt.conf` 是否为 `Prefix = .`（D13） |
| Qt 找不到模块 | 确认 `CMAKE_PREFIX_PATH` 指向 MSVC 版 Qt 6.9.3 |
| WebEngine 黑屏/GLES 警告 | 环境 GPU 限制可忽略（会回退软件渲染） |
