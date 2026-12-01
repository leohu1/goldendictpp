# 语义搜索可行性研究

> 文档导航：[索引](README.md) · [路线图](roadmap.md) · [构建](build.md) · [使用](usage.md) · [测试](testing.md) · [决策](decisions.md) · [发布](release.md)

> 日期：2026-12-01 · 项目：GoldenDict++ / Aqua（Qt6 + goldendict-ng 引擎，离线词典）
> 目标：评估"按意思找词"（semantic search）在现有离线词典环境下能做到什么程度。

## 0. 结论先行

| 级别 | 方案 | 可行度 | 代价 | 能回答的问题 |
|---|---|---|---|---|
| L1 | **词典语义关系扩展**（同义/近义/反义/分类词典抽链接） | ✅ 高，可立即做 | 0 新依赖，抽取脚本 + 几十 MB 关系库 | "高兴" → 快乐/愉快/欢喜…；相关词跳转 |
| L2 | **查询扩展 + 全文检索** | ✅ 高 | 依赖 L1，改动小 | "快乐" → 含同义表述的释义/例句（近似语义检索） |
| L3 | **离线向量检索**（ONNX 句向量 + 词表索引） | ⚠️ 中，可做可选模块 | 模型 ~95–113 MB + 索引 10–40 MB + onnxruntime | "心情很好" → 高兴/快乐；"walk slowly" → stroll/amble |
| L4 | 在线 LLM / 本地大模型 | 🔶 低（违背离线定位） | API 费用/隐私，或 GB 级模型 | 任意自然语言描述 → 词 |

**一句话**：完全自动的"任意自然语言 → 词典词条"语义搜索，纯靠现有词典数据做不到；
但 **L1+L2（词典语义关系 + 全文扩展）** 性价比最高，几天内可落地；
**L3（离线向量）** 可做成"可选下载的语言模型包"，覆盖常见词的概念检索。

## 1. 现有资产盘点

### 1.1 语义关系型词典（F:\DICT 实测存在）

| 词典 | 词条数 | 可提供的语义关系 |
|---|---:|---|
| 同义词词林2020.3.26修订版 | 69,040 | 同义/同类词群（**强**，中文核心资源） |
| 同义词大词典[辞海版][2010] | 6,754 | 同义辨析 |
| 词林在线近义词反义词 | 6,753 | 近义 + 反义 |
| 现代汉语同义词典[2009][贺国伟] | 15,806 | 同义词组 |
| 现代汉语分类词典(细目) | 101,478 | 语义分类层级 |
| 现代汉语分类大词典 | 54,282 | 语义分类 |
| 04现代汉语分类大词典 | 49,059 | 语义分类 |
| 牛津同义词词词典（英语） | 14,362 | 英文同义词 |
| Merriam-Webster's Collegiate（含同义/反义段） | 119,775 | 英文同义/反义 |

**已验证的结构**：同义词词林条目中，同组词以
`<A href="gdlookup://localhost/词">词</A><sub>编码</sub>` 形式逐个列出
（实测「高兴」→ 快、乐、欢、喜、快乐、愉快、欢乐……），可以直接批量抽取
"词 → 同组词列表"的关系，不需要理解自然语言。

### 1.2 现有检索能力（已实现）

- 精确查词 + 归一化变体（全半角/大小写/简繁/英文词形）
- 前缀建议、跨词典排序
- 全文检索（Xapian，36 本/1236 万词条已支持，查释义/例句文本）
- 正则（`re:`）与模糊（`~`）查词（2026-12 新增）
- 这些都是**词形/字面**匹配，不理解语义。

## 2. 方案细节

### L1 词典语义关系扩展（推荐第一步）

**数据流水线**（一次性离线，可作为脚本/构建工具）：

1. 用 gdcore 打开同义/近义/反义/分类词典（约 8–10 本，共 ~30 万词条）；
2. 逐个词条 `lookup`，从 HTML 里抽取 `<a href="gdlookup://localhost/词">` /
   `entry://词` 链接目标，得到关系对 `(word, related, type, dict)`；
3. 去重、过滤自身、按词典类型标注 `synonym / antonym / category / related`；
4. 存成紧凑关系库（SQLite 或分片文本，预计 30–80 MB）。

**查询**：输入词 → 关系库取邻居（毫秒级）→ 结果页新增"相关词"分组，
点击即查；也可作为查词卡片的补充块。

**评估**：人工抽查 top-20 相关词准确率；中文同义词覆盖主要靠词林 69k 词条。

### L2 查询扩展 + 全文检索（L1 的自然延伸）

- 用户查"快乐"：把同义词（高兴/愉快/欢乐…）一起作为 Xapian 查询词
  （OR/权重），在已建全文索引的 36 本词典里搜释义与例句；
- 结果按命中数与词典权重排序，标注"由同义扩展命中"；
- 解决"某个意思在哪本词典里怎么说"的问题，接近轻量语义检索；
- 成本：仅改 `fullTextSearch` 的查询构造与结果展示。

### L3 离线向量检索（可选模块）

**模型选型**（需验证许可与体积）：

| 模型 | 体积 | 许可 | 用途 |
|---|---|---|---|
| bge-small-zh-v1.5（ONNX） | ~95 MB | MIT | 中文句向量，384 维 |
| paraphrase-multilingual-MiniLM-L12-v2（ONNX int8） | ~113 MB | Apache-2.0 | 中英多语 |
| fastText cc.zh.300.bin | ~6.7 GB | CC BY-SA | 词向量，体积不可接受 |
| Chinese WordNet (Taiwan) | 4,913 synsets / 3,206 words | OMW 列表 | 覆盖太小 |
| OpenHowNet | 数十 MB | **CC BY-NC-SA 4.0（非商用）** | 与 GPLv3 分发冲突，排除 |

**可行形态**：只对**精选词表**（如 5–10 万常用中英词条）预计算向量，
int8 量化 384 维 ≈ 19–38 MB；查询时用 ONNX Runtime（CPU）编码查询，
余弦/近似最近邻返回 top-k 词条，再做词典存在性过滤。

- 首次构建：5–10 万词过模型，CPU 约 5–15 分钟（可预生成随包分发）；
- 查询延迟：模型推理 20–50 ms + 检索 <5 ms；
- 依赖：`onnxruntime`（~15–20 MB DLL）+ 模型文件（可选下载）；
- 局限：只能找"词"，不能直接读懂整段释义；词表外的词无结果。

### L4 在线 LLM / 本地大模型

- 在线：用户自备 API key，应用把"用一句话描述想查的词"发给模型生成候选词，
  再走词典查询；质量最好但依赖网络/隐私/费用，建议默认关闭、显式开启；
- 本地：1.5–7B GGUF 模型 1–5 GB、CPU 推理秒级，与"轻量离线词典"定位冲突。

## 3. 推荐路线

1. **阶段 1（3–5 天）L1**：语义关系抽取 + "相关词/近义词"结果分组 + 查词卡片补充块；
2. **阶段 2（2–3 天）L2**：同义扩展的全文检索（结果标注扩展来源）；
3. **阶段 3（2–3 周，可选安装包）L3**：ONNX 句向量 + 常用词向量索引，
   作为"语义搜索（可选模型）"开关，不装不影响主功能；
4. **阶段 4（可选）L4**：在线 LLM 插件式接入，需用户显式配置。

## 4. 风险与开放问题

- 各词典 HTML 结构不一，抽取规则需逐本适配（词林/同义词大词典/近义词反义词优先）；
- 授权：OpenHowNet 非商用不可随 GPLv3 分发；WordNet 系需保留声明；bge/MiniLM 许可友好，
  但需核对模型卡与训练数据条款；
- 向量方案需增加 onnxruntime 依赖与可选模型下载（体积/网络/版本匹配）；
- 效果评估缺少标准集，建议先做 100 词人工评测表；
- 中文分词/多字词关系、英文短语同义（牛津同义词）需单独处理。

## 5. 结论

**语义搜索可以做，但要分级**：先用现有同义词/分类词典把"语义关系"用起来（低成本、
离线、无新依赖），再用全文检索做查询扩展；向量检索作为可选增强包。
不建议一上来就引入大模型/在线服务。

## 参考链接

- OMW（Open Multilingual WordNet）中文 WordNet 规模与许可：<https://omwn.org/omw1.html>
- OpenHowNet（CC BY-NC-SA 4.0）：<https://arxiv.org/html/1901.09957v1>
- bge-small-zh-v1.5 ONNX（约 95 MB，MIT）：<https://huggingface.co/Qdrant/bge-small-zh-v1.5>
- paraphrase-multilingual-MiniLM-L12-v2 ONNX int8（约 113 MB）：
  <https://github.com/n24q02m/fastretrieval/blob/d3129d8b3eca1eabb155772f4639a2a058e37224/manifests/sentence-transformers--paraphrase-multilingual-MiniLM-L12-v2/README.md>
- fastText 中文词向量解压后约 6.74 GB：
  <https://notebooks.githubusercontent.com/view/ipynb?browser=chrome&bypass_fastly=true&color_mode=dark&commit=c969f22e975a89e75ce7da237fc46f14cafc7089&device=unknown_device&docs_host=https%3A%2F%2Fdocs.github.com&enc_url=68747470733a2f2f7261772e67697468756275736572636f6e74656e742e636f6d2f686f776172642d68616f77656e2f626c6f672e61692f633936396632326539373561383965373563653764613233376663343666313463616663373038392f5f6e6f7465626f6f6b732f323032312d30312d32322d66617374746578742d656d62656464696e67732d666f722d747261646974696f6e616c2d4368696e6573652e6970796e62&logged_in=false&nwo=howard-haowen%2Fblog.ai&path=_notebooks%2F2021-01-22-fasttext-embeddings-for-traditional-Chinese.ipynb&platform=github&repository_id=330184184&repository_type=Repository&version=134>

## 6. 实现状态（2026-12-01）

已落地 **L3 离线向量的基础实现** + 在线接口抽象：

- `src/semantic/semanticsearch.{h,cpp}`
  - 可选包目录（默认 `<exe>/semantic/` 或设置 `[semantic] modelDir=`）：
    `model_quantized.onnx`（多语 MiniLM int8，384 维）、`tokenizer.json`、
    `onnxruntime.dll`；缺失时功能优雅不可用，主程序零新依赖
  - 分词器支持 tokenizer.json 的 **WordPiece / Unigram** 两种；
    本地推理走 ORT C API（动态加载），批量推理（16 条/run）
  - 在线提供方：OpenAI 兼容 `/embeddings`（endpoint / apiKey / model 可配），
    为其它向量服务预留统一 `EmbeddingProvider` 接口
  - 索引：词表均匀采样自各词典 headword 缓存，int8 向量表
    `<settings>/semantic/{words.txt,vectors.bin,meta.json}`
- 查询语法：`sem:<一句话或词>` → 结果页「语义相关词」chip，点击即查
- 可选包脚本：`scripts/download-semantic-model.ps1`（下载模型/tokenizer/ORT）
- 设置项（settings.ini `[semantic]`）：`provider=local|online`、`modelDir`、
  `endpoint`、`apiKey`、`remoteModel`

实测（本机 24 核，CPU）：
- 400 词索引建立 5.2 s（含模型加载）；批量推理后 2000 词预计 ~30–60 s，
  6 万词约 10–15 分钟（可选包，按需构建）
- 查询延迟：首次含模型加载约 0.39 s，同进程后续查询约 12 ms
- 覆盖率/质量取决于词表：默认 6 万词、按词典均匀采样；小规模测试（200–400 词）
  只用于验证链路，结果无参考价值

设置页「语义」（设置 → 语义）：
- 提供方：离线模型 / 在线接口
- 离线模型目录：选择 / 打开（未配置时提示下载脚本）
- 语义索引：状态（就绪 N 词 / 未建立 / 建立中）+「建立索引 / 重建索引」
- 在线接口：Endpoint、API Key（密码框、本地存储提示）、在线模型名
- 用法提示：sem:<一句话或词>

待完善：
2. 常用词频表提升词表质量（目前均匀采样，缺少词频排序）；
3. 索引建立进度/取消 UI 与预构建索引分发；
4. 在线接口的真实服务适配与错误重试（当前是通用 OpenAI 兼容格式）。
