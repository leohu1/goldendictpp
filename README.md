# GoldenDict++ — Aqua Shell

以 [goldendict-ng](https://github.com/xiaoyifang/goldendict-ng) 为功能基线、遵循 Apple 设计语言（HIG）
的现代化离线词典（Windows）。QML 外壳 + C++ 引擎，无边框毛玻璃界面，支持 MDX/MDD、全文检索、
正则/模糊/语义查词与取词浮窗。

![主界面（语义搜索）](docs/screenshots/semantic-search.png)
![深色主题（多词典文章）](docs/screenshots/gdcore-dark.png)

## 状态

**0.3.0**（2026-12-01）· 真实库实测 **36 本 / 12,361,403 词条 / 0 错误** ·
完整包 372 文件 / 582.6 MB（可选含语义模型）· GPLv3。

| 能力 | 状态 |
|---|---|
| 多词典查询 / 分组 / 拖拽排序 / 历史 / 生词本 | ✅ |
| MDX/MDD（gdcore 引擎）、StarDict、DSL、XDXF、dictd | ✅ |
| 全文检索（Xapian，后台建索引/取消/ETA） | ✅ |
| 正则 `re:` / 模糊 `~` / 语义 `sem:` | ✅ |
| 取词浮窗（热键/划词/双击 Ctrl+C、多屏、不抢焦点） | ✅ |
| 中英双语、深浅色、系统强调色 | ✅ |
| 发布包 / GitHub Release 流程 | ✅ |

## 快速开始

1. 解压发布包（或 `cmake --build` 后运行 `build/msvc/goldendictpp.exe`）；
2. 设置 → 词典库：添加词典文件夹（或把词典放进 `文档\AquaDicts`）；
3. 搜索框输入单词查询；`re:` 正则、`~` 模糊、`sem:` 语义；全文 tab 需先建索引；
4. 取词：全局热键默认 `Ctrl+Alt+Q`（或应用后台时复制单词）。

详细使用见 [docs/usage.md](docs/usage.md)。

## 查词语法

| 输入 | 含义 |
|---|---|
| `词` | 普通查词（变体合并：全半角/大小写/简繁/英文词形） |
| `re:<正则>` | 正则匹配所有词条，如 `re:^apple` |
| `~<单词>` | 模糊匹配（纠错），如 `~aple` → apple |
| `sem:<短句>` | 语义搜索（需可选模型或在线接口 + 建索引） |

## 构建

仓库不含 `third_party/` 与 `build-upstream/`。克隆后可直接构建源码精简模式：

```powershell
cmake --preset builtin-release
cmake --build build/builtin
```

完整 MDX/MDD（gdcore 引擎）需按 [docs/gdcore-plan.md](docs/gdcore-plan.md) 准备引擎后
`cmake --preset msvc-release`。详见 [docs/build.md](docs/build.md) 与 [docs/clion.md](docs/clion.md)。

## 文档

| 文档 | 内容 |
|---|---|
| [docs/README.md](docs/README.md) | 文档索引 |
| [docs/roadmap.md](docs/roadmap.md) | 当前路线图与剩余工作 |
| [docs/usage.md](docs/usage.md) | 使用手册（设置/词典/查词/取词） |
| [docs/build.md](docs/build.md) / [docs/release.md](docs/release.md) | 构建 / 发布打包 |
| [docs/testing.md](docs/testing.md) | ctest 与无头自测钩子 |
| [docs/decisions.md](docs/decisions.md) | 决策记录（D1–D16） |
| [docs/plan-review.md](docs/plan-review.md) | 全面检查与验收记录 |
| [docs/history/](docs/history/) | 历史方案、阶段审计与复核记录 |

## 许可证

**GNU GPL v3**（见 [LICENSE](LICENSE)）：外壳自研；引擎层为 [goldendict-ng](https://github.com/xiaoyifang/goldendict-ng)
（GPLv3），以静态库形式链接。发布包不包含 `third_party/` 源码。
