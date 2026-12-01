# Changelog

All notable changes to GoldenDict++ / Aqua are documented here.

## [0.3.0] — 2026-12-01

### Added
- **QML 外壳 + C++ 引擎**（方案 B）：macOS 风格界面、浅色/深色主题、系统设置式布局。
- **词典管理**：文件夹扫描（后台异步，含进度与取消）、启用/停用、分组与拖动排序。
- **goldendict-ng 引擎接入**（`-DGDPP_WITH_GDCCORE=ON`）：MDX/MDD、StarDict、DSL、
  XDXF、Dictd，MDD 图片/发音资源，文章链接路由。
- **全文检索**（Xapian）：分片并行建立 + `NO_SYNC`，汉典索引 326.6 s → 112.1 s（2.88×）。
- **单词语法增强**：`re:<正则>` 正则查词、`~<单词>` 模糊查词（词表缓存 + 相似度排序）。
- **语义搜索**（可选包）：`sem:<一句话或词>`，离线多语 MiniLM ONNX（384 维）+
  ONNX Runtime 动态加载；支持 OpenAI 兼容在线 `/embeddings` 接口
  （超时/重试/HTTP 错误提示 + 设置页「测试连接」）。
- **取词浮窗**：全局热键、划词自动取词、双击 Ctrl+C、自动隐藏、多屏定位、
  无原生边框、首次显示预热、在主窗口打开。
- **翻译 / 生词本 / 历史**：离线逐词翻译、收藏与历史持久化。
- **i18n**：中文 / English，翻译完整（0 未完成）。
- **打包**：`scripts/package.ps1` 生成自包含发布包（Qt 运行时、引擎 DLL、OpenCC、
  翻译、文档、version.txt、SHA256SUMS.txt），支持 `-WithSemanticModel` 集成可选模型。

### Fixed
- 添加词典文件夹卡顿：扫描改为后台线程，UI 冻结 2081 ms → 12 ms。
- 取词浮窗原生标题栏/边框、热键取词空白、双击 Ctrl+C 失效、前进按钮不激活主窗口、
  首次显示过慢。
- 扁平化发布包的 `qt.conf`（`Prefix = ..`）导致 Qt 插件找不到、启动崩溃。
- 语义索引无法取消、索引进度不可见。
- 取词浮窗会改动主窗口查询状态（现为独立 LookupController）。

### Known limitations
- 无代码签名（SmartScreen 首次运行提示）、无自动更新、无安装包（绿色 zip）。
- 内置 MDX 解析器不完整；完整 MDX/MDD 需 gdcore 引擎（`third_party` 不在仓库内）。
- 全文索引需用户首次建立一次；语义模型默认不随包分发（可用 `-WithSemanticModel`）。
