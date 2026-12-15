# 审计报告 · 2026-12-08（优化方案五笔落地后）

> 按 `doc/design-optimization-2026-12-08.md` §14 的规范与标准判。规范在施工前写好，
> 本报告不改规范去迁就结果；判据对不上就写"不通过"或"证据不足"。
> 被审范围：`b9e11df`（P1）、`8ed6fc4`（P3）、`e5e408f`（P2）、`027cd45`（P4）、
> `a3ed246`（P8），以及三份配套文档提交 `cd53191` / `aa4de59` / `4d02d38` / `3f845af`。

**结论一句话**：五笔代码与文档笔全部落地，发布门禁（`/analyze` 0 告警 + `audit_printf`
PROBLEMS: none + 双平台 4475/0）通过；九项中七项"通过"、一项"通过（带缺口）"、一项
"不通过（已在施工中改正并留档）"；交付面的 GUI 观感仍属证据不足。

---

## 1. L2 整批 · 必查九项

| # | 项 | 判据 | 证据 | 结论 |
|---|---|---|---|---|
| N1 | 是否夹带 | 每笔 `git diff --name-only` 都在 §5 该笔范围内 | P1：`support_bundle.c/.h`、`test_core.c`、`README.md`、`main.c`（§5.1 第 4 条的文案同步）；P3：`context_service.c` 单文件；P2：`context_filter.c/.h`、`main.c`、`test_core.c`；P4：`main.c`、`app_controller.c`、`page_general.c`、`test_v2.c`（`app_controller.h` 未动：只补 notify，没有新声明）；P8：`language.c` 两条 + `main.c` 一段注释 | 通过 |
| N2 | 断言差额 | 实测与 §7 预期之差能逐条解释 | 4459 → **4475（+16）**，计划 +11，差 5 条：P1 +8 而非 +6（漏算两次 `build == true`）、P4 +6 而非 +3（多三条状态断言）。逐笔表在方案 §13.1 | 通过 |
| N3 | 变异有效 | 每笔新增测试至少能让一条断言变红 | P1：表放回最前 + 无预留旧调用 → `health`/`resources`/`truncated` 三条红（`build.log:207-209` 那次）；P2：无锁读恒返 ALL → `context_filter_mode_for_report(&revised)` 红（`:186`）；P4：去掉 `set_pause` 的 notify → 两条观察者断言红（`:194-195`）；P3/P8 无新增测试 | 通过 |
| N4 | 零告警 | `warning C` 计数为 0 | `build.log` 全文 `grep -c warning` = 0；`obj\*.nativecodeanalysis.xml` 的时间戳 20:29 证明 `/analyze` 真进了编译 | 通过 |
| N5 | 行尾与规模 | 改过的文件行尾与改前一致，规模与方案同量级 | 四个 C 文件 `crlf>0, lone_lf=0`；`README.md` 与 doc 保持 LF；每笔规模 1–6 文件、13–144 行，与 §5 描述一致 | 通过 |
| N6 | 注释仍成立 | 改过的函数周围注释逐段复读 | 新写：报告预算理由、`append` 回滚、`EVENT_TRUNCATION_RESERVE`、无锁读、`render_pause_label` 为何不走 `load()`、`RestoreDefaults` 保留哪三项。改错：`set_autostart` 里"mark_dirty 是两个视图都听的信号"（现在听 notify）、`settings_window.h` 的"指数逼近"、`log_format.h` 的"live 行没有 hold 列"、`ui_dpi.c` 的"系统 DPI 感知"、`context_filter.c` 的 8.3 缺口 | 通过 |
| N7 | 文档同步 | README / CHANGELOG / 技能事实卡与实测一致 | README 的错误预设值与"last 96"已改；技能卡改为 4475 / 54 文件 209 调用点；CHANGELOG 的 4459 是 **2.8.0 的历史条目**，不改——2.8.1 条目留到收口 | 通过（带缺口） |
| N8 | 不推翻已知取舍 | 没有把三份既有审计里"论证过不改"的项重新当缺陷 | 逐条对 §12 已关闭清单：托盘一级菜单灰底、150% 未实测、`block_log` 的 Enter（P9）、trace 调 user32（P10）均未动代码，只在 P9/P10 补了说明 | 通过 |
| N9 | 措辞分级 | 每条结论标了 14.2 的档位 | 本报告的"结论"列 | 通过 |

## 2. 整批额外四项

| # | 项 | 判据 | 证据 | 结论 |
|---|---|---|---|---|
| B1 | 发布门禁 | `analyze` 0 warning；`audit_printf` PROBLEMS: none | `cmd //c build-test.bat analyze` → ALL GREEN，`build.log` 0 warning，PREfast 产物 20:29；`python tests/tools/audit_printf.py` → 54 files / **PROBLEMS: none** | 通过 |
| B2 | 冒烟 | 三脚本无失败、无 SKIP 冒充通过 | `diagnose.ps1`：**30 PASS / 0 failure**。`e2e.ps1` 与 `stuck_key.ps1` 跑不了：两者开头都 `reg.exe export HKCU\Software\MouseMend`，本机安全策略把 `reg.exe` 列进程序黑名单并禁止绕行 | 部分通过（两项环境阻断） |
| B3 | 可回滚 | P1 与 P4 各单独 `revert` 后仍能构建 | P1 回滚：4467/0 ALL GREEN（`build.log:215`）；P4 回滚：4469/0 ALL GREEN（`build.log:216`）；均已 `reset --hard` 还原，工作区与 `4d02d38` 字节一致（`git diff --exit-code` 通过） | 通过 |
| B4 | 不变量 | §1 五条逐条对照 | ①用户态/单文件/免安装/不联网/不请求管理员：五笔均未引入服务、驱动、网络、管理员；②只在事件流判断、不生成输入：`debouncer.c` 与钩子链零改动；③不吃真人操作：未新增任何默认开启的拦截项；④每个对外数字可在诊断包复现：P1 让配置与健康不再被事件表挤掉；⑤新能力同时进体检窗与诊断包：P4 的倒计时在设置页，同一数值在报告的 `context_paused` / `pause_left_ms` | 通过 |

## 3. L1 单笔 · 逐笔结论

| 笔 | 提交 | 构建 | 断言 | 变异 | 结论 |
|---|---|---|---|---|---|
| P1 报告预算 | `b9e11df` | 双平台绿 | +8 → 4467 | 3 条红 | 通过 |
| P3 关停超时 | `8ed6fc4` | 双平台绿 | 不变 | 无（真实超时不可单测） | 通过（带缺口） |
| P2 报告去锁 | `e5e408f` | 双平台绿 | +2 → 4469 | 1 条红 | 通过 |
| P4 控制器接线 | `027cd45` | 双平台绿 | +6 → 4475 | 2 条红 | 通过 |
| P8 恢复默认文案 | `a3ed246` | 双平台绿 | 不变 | 无（纯文案） | 通过 |
| 文档对齐 | `3f845af` | 注释编译通过 | 不变 | — | 通过 |

## 4. 不符项清单

| # | 项 | 情况 | 处置 |
|---|---|---|---|
| F1 | 我在施工中写过一条错误结论 | `aa4de59` 声称"三个冒烟脚本不在仓库里"，实际在 `tests\smoke\`；我用 `find -maxdepth 3` 搜的，文件在第 4 层 | 已在 `4d02d38` 更正方案 §7 与 §14 B2、并改回技能事实卡。这条是本轮最该记的教训：**否定性结论要先确认搜索覆盖** |
| F2 | 方案 §7 的预期数字全部偏低 | 计划 +11，实测 +16 | 不改预表（那是动手前的证据），在 §13.1 记差额与来源；审计以实测为准 |
| F3 | CHANGELOG 仍是 4459 | 那是 2.8.0 的历史条目 | 不在本条线里改；2.8.1 收口时新增条目 |

## 5. 未验证清单（不许升格为通过）

- **GUI 观感**：设置窗开着时从托盘暂停、标签是否立刻变、倒计时是否真的走秒——需要人眼看。
  我只能证明"notify 会发、定时器会起、标签渲染函数被调用"，不能证明"屏幕上是那样"。
- **P3 的超时分支**：`context_service_stop` 的 `return` 只有在轮询线程卡住时才走到，无单测；
  与既有两个 stop 同源，属于同一类不可测路径。
- **`e2e.ps1` / `stuck_key.ps1`**：环境阻断（`reg.exe` 黑名单），换机器或放开黑名单才能跑。
- **125% / 150% 两页观感**：交接单 §6 的老账，本轮未动。
- **2.8.1 版本号与 CHANGELOG 条目**：收口工作，未做。

## 6. 建议

1. 先人工过一遍 P4 的观感（开壳 → 托盘暂停 → 看标签与倒计时 → 托盘 resume），这是唯一用户可见的一笔。
2. `e2e.ps1` / `stuck_key.ps1` 换一台不限制 `reg.exe` 的机器跑一次，补齐 B2 的两项。
3. 收口成 2.8.1：`version.h`、两份 README 徽章、CHANGELOG 条目（带 4475）、应用内版本说明。
4. 产品层的 A（健康结论 + 趋势）另立方案，按 §8 的边界写，不与修 bug 混批。
