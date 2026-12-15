# 机制台账（谁拥有、谁消费、怎么观察）

> 为什么有这一页：这个项目的注释、审计、设计文档都不缺，缺的是一张"这件事只在
> 这里做"的总表。于是同一个关注点会长出第二套——时间基准长出过六处，就绪状态
> 长出过三个布尔量。这张表就是防这件事的：**新增任何跨模块机制，先在这里加一行；
> 一行都加不上，说明它不该存在。**
>
> 维护规则：每次动到某一类，把该行末尾的"最后核对"改成当天日期。
> 本表只写**拥有者与规则**，不写实现细节；细节在各自的头文件注释里。

---

## 1. 时钟

| 项 | 内容 |
|---|---|
| 拥有者 | `src/core/mouse_hook.c`（`qpc_now_us`）：每个事件读一次 QPC，把**绝对微秒戳**放进 `MouseEvent.timestamp_us` |
| 消费者 | `debouncer.c` 的判定（只读 `_us`）；`main.c` 的学习采样（读 `decision.elapsed_ms`）；日志/诊断/trace（`GetTickCount64`，人类时间） |
| 规则 | 判定与间隔只读微秒；毫秒只用于超时（2000/60000）、延迟量、日志与显示；不许由一个推出另一个，唯一例外是"没有 µs 读数"的退让 |
| 失败表现 | QPC 读不到 → `timestamp_us = 0` → 引擎按毫秒解析度处理（保守方向）；两钟分歧超过 1 秒 → 判为"不是同一段时间"（挂起），回退毫秒 |
| 怎么观察 | `--diagnose` 的 `decision_clock=us`；`python tests/tools/audit_clock.py`（判定区禁止 `GetTickCount64`，豁免必须在行内标 `audit-clock: allow` 并在每次运行里单列） |
| 最后核对 | 2026-12-11（P1 判定迁移时） |

**唯一允许的字节常数量**：`DEBOUNCE_BOUNCE_DWELL_MS = 12`（固件里 chatter 的上界）、
`DEBOUNCE_BLOCK_TIMEOUT_MS = 2000`、`DEBOUNCE_CHATTER_ARM_MS = 60000`、
`RELEASE_DELAY_*` / `DRAG_HOLD_TIME_*`（用户可选的毫秒量）。加新的之前先问：
它是判定，还是超时？

## 2. 定时器（8 个 SetTimer 站点）

| 定时器 | 位置 | 周期 | 拥有者/何时停 |
|---|---|---|---|
| 延迟释放泵 | `main.c:383` | 15 ms | 只在 `releaseDelayMs > 0` 时起（`EnsureSmartDragTimer`）；无事可做时自己 `KillTimer` |
| 钩子健康 | `main.c:1178` | 3 s | `ShutdownApp` 停；判"该恢复"时重装钩子 |
| 状态心跳 | `main.c:1179` | 200 ms | `ShutdownApp` 停；挂起看门狗靠它判活 |
| 设置窗刷新 | `settings_window.c:1916/2125` | 400 ms | `suspend_live` 停（窗口隐藏即停） |
| 设置窗动画 | `settings_window.c:1875` | 16/50 ms | 同上；`anim_timer_set` 记录"定时器真的存在"，REFRESH 每 2 s 发现它死了就重启 |
| 诊断页刷新 | `page_diagnostics.c:153/170` | 500 ms | 页面销毁时停 |
| 常规页倒计时 | `page_general.c:154/178` | 1 s | 页面销毁时停 |
| 托盘版本重试 | `tray_icon.c:161` | 400 ms | 成功后自己停（最多 4 次） |

规则：**每个定时器都要能回答"窗口隐藏/程序退出时谁停它"**。答不上来就是泄漏，
不是"它会自己停"。

## 3. 线程（4 个）

| 线程 | 位置 | 周期 | 关停规则 |
|---|---|---|---|
| 前台进程轮询 | `context_service.c:141` | 300 ms | 停时**超时也保留句柄与指针**，否则工作线程的 wait 立即失败变忙循环 |
| 学习聚合 | `learning_service.c:74` | 100 ms | 同上；`ready` 最后置位、最先清除 |
| 挂起看门狗 | `hang_watchdog.c:156` | 2 s | 同上；判活靠 UI 线程每 200 ms 的心跳 |
| trace 写出 | `trace_log.c:212` | 事件驱动 | 仅 `--trace` 构建；关停时先清空队列再停 |

规则：**没有"超时就关句柄"的写法**。三处都写过这条注释，那是因为踩过一次：
关掉句柄后工作线程的 wait 立刻返回失败，循环变成忙等。

## 4. 锁（5 个）

| 锁 | 位置 | 谁进 | 规则 |
|---|---|---|---|
| 引擎临界区 | `debouncer.h` `cs` | 钩子线程 + UI 线程 | 钩子只做"微秒级"进出；读者只拷结构体 |
| 事件环 | `event_history.c` / `event_trace.c` | 钩子写、UI 读 | **钩子侧只用 `TryEnter`**，拿不到就丢并计 `busy_dropped` |
| 上下文策略 | `context_filter.h` `lock` | UI 改、轮询线程算 | 钩子**不碰**；报告路径用无锁的 `*_for_report` |
| 状态栏消息 | `status_notice.c` | UI 线程 | SRW 排他读（过期即清） |
| 学习结果 | `learning_service.h` `cs` | 工作线程写、UI 读 | 读者用 `try_snapshot`，拿不到就跳过这一帧 |

规则：**在钩子线程上，`EnterCriticalSection` 只允许出现在引擎那把锁上**，其余一律
`TryEnter`。超过 300 ms 的回调会被 Windows 静默摘钩，而摘钩是静默的。

## 5. 持久化（3 处，策略各不相同）

| 存储 | 位置 | 内容 | 损坏时 |
|---|---|---|---|
| 注册表 | `HKCU\Software\MouseMend` | 用户设置（阈值、语言、开关） | 读不出来就重置为默认；值越界时 setter 忽略并保留默认 |
| 直方图文件 | `%LOCALAPPDATA%\MouseMend\profile.dat` | 学习证据（版本 2） | 校验失败**或版本不符** → 改名 `.bak` 留档，绝不再写零覆盖 |
| 每天日志 | `%LOCALAPPDATA%\MouseMend\Log\YYYYMMDD.log` | 被拦点击记录 | 写不进去 → 一次气泡提示，然后丢掉队列 |

规则：**"用户设置"和"证据"不能合并**。一个坏了要重置，一个坏了要留档，策略相反。

## 6. 窗口消息（自定义 `WM_APP_*`）

`WM_APP_NOTIFY_BLOCKED`、`WM_APP_LOG_FLUSH`、`WM_APP_STATE_CHANGED`、`WM_APP_ADD_EXE`、
`WM_APP_ADD_EXE_FILE`、`WM_APP_SET_THRESHOLD`、`WM_APP_SET_ALL_MONITORED`、
`WM_APP_SET_MONITORED`、`WM_APP_RESTART`、`WM_APP_REBUILD_WINDOWS`
（定义与 ID 区间在 `menu_ids.h`，唯一性有单测守着）。

规则：**跨窗口只用 `PostMessage`；钩子回调里只置标志，不投递**。投递要过消息队列，
而队列有超时；钩子回调超时的后果是被摘钩。

## 7. 失败路径（三条，别当成"没事"）

| 机制 | 触发 | 产出 | 观察点 |
|---|---|---|---|
| 崩溃转储 | 未处理异常 | `%LOCALAPPDATA%\MouseMend\*.dmp` | 下次启动的气泡（同一文件只提示一次） |
| 挂起看门狗 | UI 线程 10 s 无心跳且窗口不应答 | 支持包（配置/健康/事件环） | 下次启动提示；`support_bundle` 里有 `hang_*` 字段 |
| 钩子看门狗 | 光标动了但事件数没涨，连续三次 | 重装钩子（30 s 冷却） | 状态栏提示一次；支持包带 `hook_last_recovery_ms`、`hook_drops` |

---

## 复核清单（每次动到跨模块机制时问五句）

1. 这件事现在有主人吗？还是"好几处各做一份"？
2. 新机制能不能加进上面某一行？加不上就是新增了一类，要单独成节。
3. 它的失败表现写下来了吗？没写就还没设计完。
4. 出问题时，支持包里能看到它吗？看不到就等于没有证据。
5. 钩子线程会不会因为它阻塞？会就改成"置标志 + UI 消费"。

---

*最后整体核对：2026-12-11（P0-3 首次成表，依据当天的源码与审计输出）。*
