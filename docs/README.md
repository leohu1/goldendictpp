# 文档索引

本目录是 GoldenDict++ / Aqua 的工程与使用文档。README 只保留概览，细节按职责拆分如下。

## 当前文档

| 文档 | 内容 | 类型 / 维护 |
|---|---|---|
| [roadmap.md](roadmap.md) | 当前路线图：功能矩阵、剩余工作（P2/P3/P4）、里程碑 | 活文档，随进度更新 |
| [plan-review.md](plan-review.md) | 全面检查报告与验收记录（P0–P2 各批） | 验收快照 |
| [decisions.md](decisions.md) | 架构与实现决策记录（D1–D15，含理由/影响） | 活文档 |
| [usage.md](usage.md) | 使用手册：设置、词典管理、查词语法、取词、翻译/生词本 | 活文档 |
| [testing.md](testing.md) | 测试与无头自测：ctest、`AQUA_*` 钩子、CI | 活文档 |
| [build.md](build.md) | 构建与部署：源码精简模式 / gdcore 完整模式、Presets、打包 | 活文档 |
| [release.md](release.md) | 发布流程：打包脚本、校验、GitHub Release | 活文档 |
| [clion.md](clion.md) | CLion 配置与调试 | 活文档 |
| [gdcore-plan.md](gdcore-plan.md) | goldendict-ng 编译为 gdcore 的工程日志/步骤 | 工程日志 |
| [index-performance.md](index-performance.md) | 全文索引速度分析与优化记录（实测数据） | 归档数据 |
| [semantic-search.md](semantic-search.md) | 语义搜索可行性研究与实现说明 | 研究 + 实现 |

## 历史文档（`history/`）

| 文档 | 内容 |
|---|---|
| [history/reviews.md](history/reviews.md) | 2026-11-30 ~ 12-01 历次路线图复核与阶段快照（旧路线图 + 复核记录） |
| [history/audit-m0-m6.md](history/audit-m0-m6.md) | M0–M6 阶段审计快照 |
| [history/design-proposal.md](history/design-proposal.md) | 初版实现方案（Apple HIG 外壳设计） |

## 约定

- 路线图中的数字一律以实测（`AQUA_DIAG` / 计时日志 / `ctest`）为准（D3）。
- “决策”一旦记录编号（D#）只追加、不覆盖；推翻时新增决策并注明取代关系。
- 发布包、构建产物、`third_party/` 不进入仓库，构建与打包步骤见 [build.md](build.md)
  与 [release.md](release.md)。
