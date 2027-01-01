# 接口状态标记（P5 / X2 机制 M3）

> 目的：把"这个契约能不能动"从口头约定变成**显式、可检索、可断言**的事实。
> 每个契约头文件在 `#pragma once` 前带一行 `// status: <freeze|candidate|draft> — <理由>`。
> `tools/check_m1.py` 会解析本表并校验两件事：头文件里的标记与本表一致；`draft` 契约的任何符号不得出现在 `.def` 导出里。

## 三档语义

| 状态 | 含义 | 改动成本 |
|---|---|---|
| **freeze** | 已定稿。改动等于破坏外部契约（磁盘格式、已发布二进制、第三方依赖） | 必须走版本升级 + 兼容迁移，不能顺手改 |
| **candidate** | 已稳定但仍在演进。M7/M8 的功能会给它加东西 | 可以改，须同步改测试与文档 |
| **draft** | 尚未定稿。词汇/形状还在变，冻结它就是给未来留 `Misc2` | 随便改，不承诺兼容 |

## 清单

| 头文件 | 状态 | 理由 |
|---|---|---|
| `framework/include/imfw/dat_format.hpp` | freeze | 磁盘布局被 mkdat 的 sha256 与 lexicon_guard 双向钉死，改动即破坏已发布词库 |
| `framework/include/imfw/intent.hpp` | draft | 路由词汇仍在生长（M3 标点/全半角、M7 控制台），冻结枚举等于留 `Misc2` |
| `framework/include/imfw/settings_ui.hpp` | draft | M6 已落具体对话框，这条缝的形状尚未收敛，随时可能被真实 UI 取代 |
| `framework/include/imfw/engine.hpp` | candidate | 每种方案都要实现的主路径；M7 控制台/RichEdit 场景还会加调用点 |
| `framework/include/imfw/scheme.hpp` | candidate | 方案策略契约；M3 标点、M7 场景已多次扩展其成员 |
| `framework/include/imfw/session.hpp` | candidate | 会话状态机；M5 整句与用户词典已加过入口 |
| `framework/include/imfw/session_state.hpp` | candidate | 会话不可变快照，随 session 一起演进 |
| `framework/include/imfw/port.hpp` | candidate | 平台端口抽象；前端替换（X4）前不再收窄 |
| `framework/include/imfw/ui_backend.hpp` | candidate | UI 后端接口；软键盘/U6 已扩过一轮 |
| `framework/include/imfw/settings_store.hpp` | candidate | 设置持久化契约；新增设置项即改它 |
| `framework/include/imfw/code_table.hpp` | candidate | 码表查询；排序语义（rank）正被第 14 轮重新审视 |
| `framework/include/imfw/candidate_pager.hpp` | candidate | 候选分页；候选个数/翻页键位方案仍可变 |
| `framework/include/imfw/host.hpp` | candidate | 宿主装配入口；M7 的控件场景可能新增入口 |
| `framework/include/imfw/scheme_registry.hpp` | candidate | 方案注册；双方案/双实例隔离（P1）会碰它 |
| `pinyin/include/rospinyin/pinyin_session.hpp` | candidate | 拼音会话；M5 整句提升段刚改过（DEF-013 待修） |
| `pinyin/include/rospinyin/sentence_decode.hpp` | candidate | Viterbi 解码契约；M5 的 3,000,000 固定分属实现细节而非契约 |
| `pinyin/include/rospinyin/user_lexicon.hpp` | candidate | 用户词典；DEF-004/005/006 均落在此契约内修过 |
| `pinyin/include/rospinyin/dat_source.hpp` | candidate | 数据源策略；DEF-004 的临时路径策略增过 API |
| `pinyin/include/rospinyin/lexicon_guard.hpp` | candidate | 冻结资产的校验策略：值会被 bump，契约形状不变 |
| `pinyin/include/rospinyin/umode_index.hpp` | candidate | U 模式部件拼音索引：首版 U1/M6-F2 落地，数据格式与查询面仍在演进 |
| `pinyin/include/rospinyin/scheme.hpp` | candidate | 拼音方案对 `imfw::Scheme` 的实现声明 |
| `pinyin/include/rospinyin/pinyin.hpp` | candidate | 拼音库对外入口聚合头 |

## 门禁断言（check_m1 内）

1. 本表列出的每个头文件都存在，且含与表中一致的 `// status:` 行。
2. 表条目不少于 18 条（防止有人靠删表让检查变绿）。
3. 三个 `.def` 的导出符号，不得在任一 `draft` 头文件中出现。
4. `dat_format.hpp` 必须保持 `freeze`——它是唯一被二进制钉死的契约。
