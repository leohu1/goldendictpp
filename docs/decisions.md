# 决策记录（ADR）

只追加、不覆盖；推翻旧决策时新增一条并注明取代关系。路线图中的数字以实测为准（见 D3）。

| 编号 | 决策 | 理由 / 影响 |
|---|---|---|
| **D1** | 内置 MDX 解析器冻结，MDX/MDD 一律走 gdcore | 内置解析器词条表/索引有缺陷（查询恒 0 命中）；gdcore（goldendict-ng）完整正确。内置解析器保留给非 MDX 格式与极端回退；若脱离 gdcore 需重写 header/key-block/record-block（估 3–5 天）。 |
| **D2** | 取词弹窗默认关闭、不抢焦点 | 早期“是否在其他应用复制”的判断不可靠；`Qt.Tool \| FramelessWindowHint \| WindowStaysOnTopHint \| WindowDoesNotAcceptFocus`，避免抢键盘。 |
| **D3** | 路线图/性能只记录实测数据 | 数字以 `AQUA_DIAG`、计时日志、`ctest` 为准；不写估算值当作结果。 |
| **D4** | 发音用 `QAudioDecoder` + `QAudioSink`，不用 `QMediaPlayer` | 本机 `QMediaPlayer` 只推进位置不出声（解码正常、status→EndOfMedia）；PCM 走 `QAudioSink` 正常。 |
| **D5** | 绝不修改系统音频配置 | 早期排查静音曾临时解除静音/调音量，已移除；应用内设备选择默认“跟随系统默认”，只读状态。 |
| **D6** | 不引入 WebChannel 页面桥 | 该 Qt/WebEngine 组合下 QWebChannel 注入会崩溃（0xC0000005）；改用渲染期重写 HTML（喇叭→`▶` 锚点），走已稳定的导航路径。 |
| **D7** | 词典自定义链接统一走 https 哨兵再路由 | Chromium 从 `file://` 页面点击自定义 scheme 会被拦截；`ArticleHtml::rewriteCustomLinks` 把 `gdlookup/entry/...` 改写成 `https://aqua.invalid/link?u=<编码>`，QML 侧解码后交给 `resolveArticleLink`。 |
| **D8** | 设置与索引目录跟随 `AQUA_SETTINGS` / settings 目录 | 便于测试隔离与便携化：`gdcore-index/`、`headwords/`、`semantic/` 均在 settings 同目录。 |
| **D9** | 全文索引分片并行 + `DB_NO_SYNC` | 汉典建索引 326.6 s → 112.1 s（2.88×）；分片用 `dict->duplicate()` + 临时 Xapian 库 `compact()` 合并，最后只调用上游 `makeFTSIndex()` 补完成标记。 |
| **D10** | 取词浮窗使用独立 `LookupController` | 扫描不改变主窗口当前词/历史；浮窗与主窗口各自维护查询状态（main 中第二个实例 `scanLookup`）。 |
| **D11** | 语义搜索为“可选包 + Provider 抽象” | 离线多语 MiniLM ONNX + ONNX Runtime 动态加载（未安装时功能优雅禁用）；在线接口为 OpenAI 兼容 `/embeddings`，统一 `EmbeddingProvider` 接口；模型不随默认包分发，可用 `package.ps1 -WithSemanticModel` 集成。 |
| **D12** | 词典扫描改为后台线程（异步） | 添加文件夹不再冻结 UI（200 本场景 2081 ms → 12 ms）；扫描中请求合并，进度/取消 UI；启动首扫保持同步（17–36 ms，保证首屏与钩子确定性）。 |
| **D13** | 发布包扁平化并重写 `qt.conf` | install 布局的 `Prefix = ..` 在扁平化后会让 Qt 插件指向包外、启动崩溃；`package.ps1` 改为 `Prefix = .`。 |
| **D14** | 双击 Ctrl+C 用剪贴板更新时序判定 | 低级键盘钩子在本环境收不到事件、后台窗口 `GetAsyncKeyState` 恒 0；改为应用不在前台时两次剪贴板更新间隔 < 700 ms 即触发。 |
| **D15** | EPWING 非 ASCII 路径用 ASCII junction 兜底 | 上游 libeb `eb_bind` 只接受本地 8-bit 路径；非 ASCII 书目录自动 `mklink /J` 到 `<settings>/epwing-ascii/book-<hash>`。路径问题解决后上游仍报 `EB_ERR_FAIL_READ_TEXT`，属 libeb 对 ebz/字体支持问题，保留记录。 |
| **D16** | 仓库不含 `third_party/`、`build-upstream/`、`dist/` | 体积过大；克隆后默认构建内置解析器模式（`builtin-release`），CI 同样如此；完整 MDX/MDD 按 `gdcore-plan.md` 准备引擎后 `-DGDPP_WITH_GDCCORE=ON`。 |

## 相关文档

- 路线图：[roadmap.md](roadmap.md)
- 构建：[build.md](build.md)
- 发布：[release.md](release.md)
- 历史决策背景：[history/reviews.md](history/reviews.md)、[history/design-proposal.md](history/design-proposal.md)
