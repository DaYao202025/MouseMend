# Changelog / 更新记录

## 2.9.2 — 2026-12-11

> 日志从「记了几次」变成「能解释为什么」：每行带上判定实际比较的间隔、原因、
> 上一次按下是否抖动。

### 新增 / Added

- **被拦点击的日志每行新增六列**：`elapsed_us`（判定比较的微秒间隔）、`reason`
  （threshold / release / deferring / wheel / defer）、`chatter`（上一次按下是否被判为
  抖动）、`first`（是否该按键的第一个事件）、`defer`（抬起是否被有意暂扣）、`dwell_us`（这一行背后的那次按下持续了多久）。
  列**只追加、不重排**：旧文件与新文件可以并排读，前五列位置不变。
  为什么是这些：只有「left pressed, threshold 50」时，2 ms 的触点抖动与 40 ms 的抖动
  在文件里长得一模一样，"阈值是不是错了"这个问题没法回答。
- **保留 30 天**：启动时与跨天时按文件名删除更早的日文件。只删名字恰好是
  `YYYYMMDD.log` 的文件，不递归、不碰别的名字；剪枝用文件名里的日期而不是文件的
  时间戳，因为拷到别的机器上时间会变、名字不会。
- 目录里写一份 `Log/README.txt`，逐段解释 `reason` 的取值与那三个 yes/no 列。
  列名仍只写在数据文件的表头里，这与说明分工：**表头给名字，说明给含义**，
  避免两处各维护一份列清单。

### 内部 / Internal

- 版本说明去掉 2.8.1 一条：CHANGELOG 的 2.8.1 在 2.8.2 时已并入 2.8.2 条目、从未单独发布，
  应用内却还留着它（旧文案还提「学习页的图有了刻度」——图已删）。断言 −2（两语言各少一条边界断言）。
- `block_log_push` 改为接收 `DebounceDecision`：日志记的是判定的输入，不是对它的复述。
  `elapsed_ms` 仍是「距日志基准的毫秒」（用来生成时间戳），与判定间隔不是一回事，
  两者在结构体里分开放。
- 文件表头同步到十列。不同步的话表头五行、数据十行，Excel 会把整列错位。

### 测试 / Tests

- **4843 条断言 / 0 失败**，x64 与 x86 同数，`/analyze` 零告警。
- 新增：六列的值与列数（11 列 = 10 个制表符）、`dwell` 的两种写法（有按下与没按下）；30 天剪枝在真实临时目录上验证
  「删旧、留新、非日文件名不碰、窗口为 0 被拒绝」。
- 剪枝是程序里唯一的删除路径，所以额外补了「文件确实先存在」的守卫：
  没有它，`已删除` 这条断言在文件根本没创建成功时也会通过——那才是"测了个寂寞"。
- **变异验证**：把剪枝条件改成「永不删除」，`test_v2.c:718` 变红；还原后 4843/0。

## 2.9.1 — 2026-12-11

> 退出不再一键无声：默认先问一句，问句里写明去哪儿关掉它。

### 新增 / Added

- **常规页新增「退出时询问（不再直接关闭）」，默认开**。托盘「退出」先弹确认框：
  标题「要退出 MouseMend 吗？」，正文第一句说明后果（程序不运行时防护也停止），
  第二句写明「本提示可以在『设置 - 常规』里关闭」——不写这一句，用户就得自己去找
  关掉它的地方。
- 确认框的默认按钮是「否」：回车与默认焦点不会把程序关掉，一个以常驻为职责的程序
  不该被一次回车结束。关掉这个选项后，行为回到 2.9.0：托盘「退出」直接关闭。
- 只拦「退出」这一个入口。关闭设置窗体本来就只是收进托盘，不退出程序；系统关机与
  注销不走这里（那是 Windows 的流程，问一句也拦不住）。

### 内部 / Internal

- 新设置项按既有六处同步：`Preferences` 字段与默认值、`settings_load/save`、
  `settings_mirror_same_settings`、`app_controller` 的 setter、常规页的
  load/dirty/commit、两语言字符串；另有 `IDM_TOGGLE_CONFIRM_EXIT` 进
  `command_classify` 的 MENU 组。
- 默认值在 `InitializeApp` 里显式写 true：`AppState` 是零初始化，`false` 是「不问」，
  与产品默认正好相反——这类「默认值不是零值」的字段必须显式设置。

### 测试 / Tests

- 4825 条断言 / 0 失败，x64 与 x86 同数，零告警。
- 新增：`preferences_confirm_exit` 的决策（NULL／零值／开启）与命令归类 4 条；
  镜像比较补上 `auto_rebuild_windows` 与 `confirm_on_exit`——这两个字段此前**没有任何
  断言**，漏掉的表现是「托盘改了、窗口还显示旧值，并把旧值再提交一次」。

## 2.9.0 — 2026-12-11

> 阈值不再是「大概」：设 40 就按 40 拦，滚轮三档互不相同，同一次抖动不会因为落在
> 时钟刻度上的位置不同而时拦时放。判定改用微秒，学习建议给出的毫秒数过滤器真能做到。

### 修复 / Fixed

- **阈值按字面生效**：以前每个阈值都被向下吸附到 15.6 ms 的时钟台阶——设 20 与 30
  实际都按 15 拦，35 与 40 都按 31，50 与 60 都按 46。所谓「三个预设」，按钮其实只有
  两档、滚轮也只有两档。现在 40 / 50 / 60 与滚轮 20 / 30 / 35 拦住的是不同的间隔。
- **同一次抖动不再看运气**：间隔原来按毫秒读，同一个真实间隔落在时钟刻度的不同位置
  会读到相邻两个台阶，判定的结果因此由相位决定。现在判定读 QPC 微秒，相位不再影响
  结论；相位矩阵把六种「真实间隔 × 阈值」各用两种相位钉成断言。
- **学习建议给出能实现的数**：直方图桶宽 1 ms，但喂进去的是 15.6 ms 的台阶值，于是
  建议会给出 19、60 这类过滤器无法区分的数字，点「采用」之后行为不变。现在样本是
  真毫秒，「采用」之后行为真的会变。
- **首事件的间隔口径**：无基线时按「从零点到现在的距离」比较（这是改动前比较时看到
  的值），而不是当成 0——否则每个会话的第一次按下都会被判成弹跳。

### 内部 / Internal

- 判定与状态戳统一到一条时钟：`_us` 只服务判定，毫秒继续服务超时、延迟与显示，两者
  不由对方推出。`audit_clock.py` 在 CI 里强制这条规则；唯一的毫秒豁免（延迟量）带
  `audit-clock: allow` 标记，并在每次运行里单列，不被静默删掉。
- 学习页删掉图表的全部残留：四个永远隐藏的控件、三条只喂它们的文案、一段写进隐藏控件
  的建议后果、一处被吞成 `/n` 的注释。文件头改成「为什么用表格」。
- 新增 `doc/mechanisms.md`（七类机制的拥有者与失败表现）与 CI 工作流（两平台构建、
  单测、两个静态审计）。
- 默认配置下不再每次点击起停一个无事可做的 15 ms 定时器；延迟释放的「可以延迟」与
  「定时器在」只在 `deferred_timer_arm/disarm` 一处改。
- 直方图文件版本升到 2：旧文件的桶表示的是时钟台阶而不是毫秒，混读会把数据解释成
  「这只开关在 15 ms 抖动」。旧文件改名 `.bak` 留档，计数从零开始。

### 测试 / Tests

- **4793 条断言 / 0 失败**，x64 与 x86 同数，`/analyze` 零告警。
- 新增：相位不变性 24 条（六行 × 两相位 × 判定与记录值），判定可复现性 4 条。

## 2.8.2 — 2026-12-10

> **注（2026-12-11）**：本版发布前学习页已把图表换成表格（`4bda05c`）。下面关于图表缩放、
> 平移、刻度、拖阈值线的条目记录的是当时的取舍与实现，不是现在界面上还有的东西；
> 残留的控件、文案与注释已在后续提交里删除。

> 补齐"两个视图说的是同一件事"：托盘的四处改动立刻反映到设置窗体，暂停剩余时间开始走秒。
> 诊断报告在点击记录满时不再丢掉设置、健康与资源三节。
> 另修两处只在故障线程上才会暴露的关停与取锁问题。

### 新增 / Added

- **学习页直方图能被读懂，也能被问**：图上方写明「刻度 N 次」——柱子到底代表几次；两条虚线
  各自带上名字（当前阈值 / 建议值）；下方加上 1–200 ms 的刻度与一行轴说明，并写明「记录步进
  约 16 ms」：毫秒时钟有 15.6 ms 台阶，不说清楚，1 ms 的差别会被当成有意义的差别。还没有样本时，
  图中央直接说"正常用一会儿鼠标再回来"，而不是显示一张空图让人以为"我的鼠标很好"；
  刻度标签放不下就少放几个（两端永远保留），因为两个数字叠在一起会被读成一个错的数字。
  鼠标移到图上会亮起那一列并给出两个数字：这一列有多少次抖动与点击；以及**把阈值设成这一列
  会发生什么**（多挡几次抖动、吃掉几次真实点击）。后者与「建议值」出自同一个计算，二者不会打架。
  想看细的一段可以放大：拖动平移、按住 Ctrl 拖动或滚轮缩放、双击复位；坐标轴与图上所有线
  都跟着可见区间走，放大时柱高刻度也只按看得见的部分算，不会被远处的峰值压平。
  黑色的阈值线可以直接拖：松手才写入，拖过头再拖回来不会留下中间值。
  图拆成上下两张——弹跳一张、正常点击一张，各用各的纵轴：以前一张图里 1296 次弹跳把刻度
  顶到 2000，整行人手只剩一两像素，看起来像没有数据。纵轴遇到这种单峰会按次高值定刻度，
  那根超出的柱子画到顶并标出真实次数；列宽也跟着缩放变（全轴 16 ms 一格），不再是一排头发丝。
  打开时按数据自动取景，不再是「左边一根巨柱、右边一片空」的全轴；鼠标移到图上，竖虚线跟着走，
  读数条显示这一列（含占比与「阈值挪到这里会怎样」）；拖黑线改阈值、拖空白处框选放大、滚轮缩放、
  双击复位。横轴下面一句话说清左右两段分别是什么，阈值左侧的人手做不到区还铺了浅底。
- **学习页的图全部移除**：这一页现在只有开关、按键选择、一句状态、一张四列明细表、分页行、一句「学习到的建议」。图在这几个版本里被反复改造（刻度、悬停读数、缩放、双面板、自动取景、语义轴），最后结论是它回答的是「间隔分布长什么样」，而用户只问「挡得对不对、要不要改」。`chart.c` / `chart.h` 连同它的一百多条断言已删除。
  The chart is gone from this page; a four-column table says what happened in each band.

- **学习页不再画图，改成一张明细表**：四列「间隔（ms）/ 抖动 / 点击 / 说明」，每一档间隔都用一句话说清它发生了什么，并带上真正相关的数字：「全部拦下，但其中 N 次是正常点击——被误伤了」「全部放行，但 N 次抖动被漏掉了」。空档不占行。柱子的高度说不出这些，句子可以。
  The learning chart can now be read - and asked: hover a column for its counts and what moving
  the threshold there would do; drag to pan, Ctrl+drag or the wheel to zoom, double-click to reset.

- **设置窗体每个选项都有悬停提示**：标题只能给出设置的名字，给不出"什么时候生效、代价是什么、
  不会动什么"。26 条提示写在语言表里（中英各一套，跟着占位符校验走），悬停即读，
  不占页面一行、也不会被误认为一个可勾选的设置。切换语言时提示跟着换，不需要重开窗口。
  Every control on the settings pages now explains itself on hover.

### 修复 / Fixed

- **托盘的四处写入绕过控制器**：暂停/恢复、开机自启、「开机时打开窗体」、「不拦截当前程序」
  原来直接改状态或直写 Run 项，而设置窗体只在打开时读一次——改完要关掉重开才一致。
  四处改走 `app_controller_*`，并给 `set_pause` / `set_open_window_on_start` / `set_autostart`
  补上 `notify()`（三个 setter 早就写好，一直没人调用）。常规页的暂停标签另加 1 秒定时器，
  只在页面可见时运行，而且只重画这一个标签——它不走 `load()`，否则会覆盖用户正在编辑的草稿。
  Tray changes reach the open settings window at once, and the pause label counts down.

- **诊断报告在满环时丢三节**：事件上限从 96 涨到 256，报告预算还是 24576 字符，
  满环里再有一部分拦截行，`settings` / `health` / `resources` 就被静默挤出缓冲区——
  而"误触太多"的用户必然满环，最该看配置的人拿到的是没有配置的报告。
  事件表改写到末尾、预算提到 40960、放不下的行整行回滚并在末尾注明省略了多少条。
  A full click history no longer pushes the sections out of the report.

- **`context_service_stop` 超时仍关句柄**：等 3 秒不管结果都 `CloseHandle` 并把指针置空，
  卡住的轮询线程于是带着已关闭的句柄继续跑，`wait` 立即失败 → 300 ms 的睡眠消失 → 忙循环。
  与 2026-11-28 第 1 条同一个错误，`learning_service_stop` 与 `hang_watchdog_stop` 当时都改了，
  这里漏掉一处。超时改为保留句柄与指针。

- **采集路径为读一个模式而等锁**：崩溃与挂起报告经 `context_filter_get_mode` 取共享锁，
  而 `context_filter_add_path` 在独占锁内调用 `GetLongPathNameW`——锁可能卡在文件系统上。
  新增 `context_filter_mode_for_report()`：一次无锁读 + 同样的范围钳制，只给报告与状态灯用，
  允许落后一次模式变更。

- **「恢复默认」承诺过多**：确认框写"所有设置"，而实现有意保留语言与两个启动偏好。
  改为列出真正会重置的项目（阈值、开关、名单、学习数据）。

### 说明 / Notes

- 单测 4475 checks / 0 failures，零告警（含 `/analyze`）。
- 诊断包里的报告多了一行 `truncated: N older events omitted`：截断不再是静默的。
  包内 README 与根 README 的"最近 96 条"同步改为最多 256 条。
- 审计按 `doc/design-optimization-2026-12-08.md` §14 做，结论在
  `doc/audit-optimization-2026-12-08.md`。

## 2.8.0 — 2026-12-05

> 显示缩放的收尾：窗口在缩放变化后原地重建，托盘不再失效，字号与状态栏跟着比例走。
> 另修几处只在缩放或常规页里才暴露的布局缺陷；托盘菜单的一级外观差异查清后接受。

### 新增 / Added

- **缩放变化后原地重建窗口**：`WM_SETTINGCHANGE` 的 `0x009F`（`SPI_SETLOGICALDPIOVERRIDE`）到达后
  投递 `WM_APP_REBUILD_WINDOWS`，回到消息循环再销毁/重建——不在窗口过程里原地销毁，避免重入。
  设置壳先确认草稿、再先于所有者关闭（壳在 `WM_DESTROY` 里 `EnableWindow(owner)`，顺序反了会去
  启用一个不存在的窗口）；关于/帮助是模态、有自己的消息循环，跳过不重建（它们开着时这一次缩放
  不会重建，关掉后再切一次即可）。
  A display scale change now rebuilds the window in place instead of asking for a restart.

- **常规页新增「显示缩放变化时自动重建窗口」**（默认勾选）：取消勾选则改回弹窗询问——确定重启、
  取消先这样用。值持久化到 `HKCU\Software\MouseMend\AutoRebuildWindows`，缺省 1。
  An opt-out on the General page: unticked, a scale change asks before rebuilding.

### 修复 / Fixed

- **切换两次缩放后托盘失效**：Explorer 重建通知区期间 `NIM_SETVERSION` 可能失败，失败后也不会自己
  恢复。现在只重协商版本（400 ms ×4），并为协商不回来的情况补旧协议兜底：`WM_LBUTTONDBLCLK`
  开窗、`WM_RBUTTONUP` 用光标位置弹菜单。v4 是优化，不再是可用性的前提。
  The tray icon stopped answering after the second scale change; both icon protocols are handled now.

- **状态栏悬空、压住按钮行**：`WM_SIZE` 漏了 `status_bar_resize`，状态栏停在模板底边；窗口变高后
  它就悬在测试区中间。`status_bar.h` 早就写明“可缩放窗口要在 WM_SIZE 里再调一次”。
  The status bar stayed at the template's bottom and floated over the button row.

- **日志与状态灯字号小一号**：字体按 `GetDeviceCaps` 返回的登录时系统 DPI（96）创建，PMv2 之后
  它不再跟随显示器。新增 `ui_dpi_window()`（动态 `GetDpiForWindow`，取不到回退），三处字体改用它。
  Log and status-light fonts were built at the login-time system DPI.

- **「恢复默认」是一个无字灰块**：资源里文字为空，`apply_shell_language()` 没给它设文字，
  `layout()` 又只移动了关于/确定/取消，结果关于压在它上面，只露出右边一条灰边。
  Restore Defaults had no caption and sat under About.

- **常规页「打开文件夹」与日志开关重叠**：按钮移到下拉同列后，日志复选框仍占 200 DLU 宽，把按钮
  压得只剩一条灰边。复选框收到 90 DLU，两者之间留 4 DLU。
  The Open folder button overlapped the log checkbox after it moved into the combo column.

- **重启提示的正文过时**：旧文说“程序按启动时比例绘制、窗口被 Windows 拉伸、文字发虚”，这是
  v1 系统感知时代的事实，PMv2 之后不成立——文字是清晰的，只是布局没按新比例重排。改为“窗口按
  旧比例排版、控件对不齐”，动作仍是重启。
  The restart prompt still described bitmap stretching, which PerMonitorV2 made untrue.

- **测试日志/波纹偶发停更**：根因是 ANIM 定时器只记“期望速率”（`anim_fast`），不看 `SetTimer`
  返回值；失败后同速率调用被守卫跳过，重试路径自关，而 REFRESH 每次无条件重启所以还活着。改为
  `anim_timer_set` 记真实存在 + REFRESH 2 秒心跳兜底；支持包带 `anim_restarts`。
  The animation timer now tracks whether it actually exists and is restarted by a heartbeat.

- **点击统计被封顶/回落**：右上的“点击 N 次”原来从 256 条历史环重建（一次点击 down+up 两条，
  最多 128 次；环满后成对淘汰，边界拆对还会回落）。改为引擎累计按下次数的会话差值，滚轮与释放不计；
  头部在刷新定时器里读快照，不再依赖 ANIM 定时器；分组标题写明“本窗口”。
  The click count was capped by the history ring; it is now a session delta of the engine's press counter.

- **钩子写日志环等锁**：钩子线程写 trace/history 改用 `TryEnterCriticalSection`，拿不到锁就丢这一条
  并用 `busy_dropped` 计数。回调不再可能因诊断日志的锁超过 300 ms 被 Windows 静默摘钩。
  The hook no longer waits for the diagnostic rings' lock.

- **名单页与学习页下方的空白**：设置壳把页面拉伸到页签的客户区，但控件停在模板坐标，多出来的
  高度一直空着。白/黑名单的列表与学习页图表改为按客户区重排，按钮与图例锚定底部。
  The program lists and the learning chart left a gap at the bottom; both now fill the page.

### 说明 / Notes

- 清单补 `supportedOS`（Win7–Win11）。版本判断本来就用 `RtlGetVersion` 读真实 build，不受影响；
  受影响的是读这个声明的 shell 路径。
- 已知外观差异：PerMonitorV2 下托盘一级菜单可能呈旧式灰底，二级/三级仍是新样式。实测排除了
  DPI 感知上下文、所有者 DPI、`supportedOS`、所有者可见性、滚动条与启动方式；属于 Windows 11
  shell 的进程级主题锁（进程经历过一次显示变化才可能锁上新样式，且不保证），应用侧无可控参数，
  接受并记录。
- 支持包新增 `hook_last_recovery_ms`（上次成功恢复距今，0=从未）与 `hook_drops`（因环锁被丢弃的
  诊断条数）：Release 下没有日志，这两个值让“钩子出过事、当时有没有压力”可被事后看见。
- 单测 4459 checks / 0 failures，零告警。

## 2.7.0 — 2026-12-01

> 设置窗体：托盘里能做的每一项，窗体里都能做，而且带按钮、说明与状态。
> 顺带修掉三处只有在这个窗体里才暴露的缺陷，并把整个程序改成 DPI 感知。

### 新增 / Added

- **设置窗体**（六个页签，托盘入口与体检窗体的「设置」按钮都能打开）：
  - **常规**：启用防护、暂停、语言、开机自启、开机打开窗体、拦截提示、日志开关；
  - **阈值与手感**：七个按键各自的开关与阈值滑块（1–200 ms，可 ±5）、松手延迟、
    拖拽距离、智能拖拽保护；
  - **白名单 / 黑名单**：模式三选一、列表增删、一键添加"当前程序"（按钮上写明是哪个程序）、
    从文件添加；
  - **自学习**：两行分布图（弹跳 / 人手）、当前阈值与建议值的位置、影子数字
    （"若采用会多挡几次、少挡几次"）、采用与清空；
  - **诊断**：统计块、实时事件流（与体检窗口同一份数据）、导出诊断包、恢复默认。
  - 草稿模型：值控件改动不立即写注册表，按「确定」一次提交；托盘在窗口开着时改了设置，
    窗口会先提示再关闭，不会静默丢改动。
  A settings window with six tabs: general, buttons and feel, white list, black list,
  self-learning with its histogram, and diagnostics. Values are drafted and written
  on OK; a change made from the tray warns before the window closes.

- **DPI 感知**：程序不再是"位图拉伸"的 DPI-unaware 程序，125%/150% 缩放下文字清晰、
  布局按真实 DPI 重排。
  The program is DPI aware now: at 125% and 150% scaling the text is crisp instead of a
  stretched bitmap.

### 修复 / Fixed

- **设置页被页签控件压住**：页面建在了页签的 z 序下方，页签把自身底色画在页面上，
  看起来像"半透明页"。现在页面置顶，并在切页时重画背景。
  A settings page could sit under the tab strip and the window looked washed out.
- **「启用防护」显示与实际相反**：它绑的是"钩子是否装着"这个运行时读数，于是每个按键都
  关掉后仍显示「防护中」，点确定还会把刚关掉的防护重新打开。现在绑"是否至少有一个按键
  被监控"。
  The protection box read "on" while every button was off, and pressing OK turned
  filtering back on.
- **立即生效命令互相撞号**：`IDM_RESTORE_DEFAULTS` 的数值与窗体自己的「取消」按钮相同，
  于是点「恢复默认设置」会静默关掉窗口（既不弹确认也不执行）。命令改走专用消息。
  Pressing "restore defaults" closed the window silently: that command's id was the
  same number as the dialog's Cancel button.

### 其它 / Other

- 版本说明的每个版本最多 5 行（大版本）/ 3 行（小版本），由单测守着。

## 2.5.2 — 2026-11-29

> 一轮完整审计（自查 + 第三方盲审）之后修的四条，加上版本说明的行数规矩。

### 修复 / Fixed

- **连续两次按下会漏拦**：判定的门控写成了"上一次按下还没配对松手就整段跳过"。磨损微动的
  真实波形正是 `down, down, up, up`，第二次按下因此逃过全部阈值判定——**过滤器在它最该
  生效的那阵爆发里失效**。现在每个按下都要过阈值，`isBlocked` 只负责配对松手。
  Two presses in a row could slip past the filter: the second down arrived while the
  first was still waiting for its release, and skipped every test. Every press is
  judged now.
- **崩溃转储放了却没告知**：诊断包写不出来时，转储被挪到日志目录（`crash_*.dmp`），
  但下次启动只在找 `MouseMend-crash-*.zip`，于是**最需要报告的那次崩溃，用户永远不知道
  它存在**。现在也会找到那份转储并提示。
  A dump kept next to the log when the bundle could not be written was never announced;
  the next start looked only for `*.zip`.
- **落盘不因切换开关或采纳建议而清零**：开关、采纳、恢复默认三条路径原本都会清空直方图，
  加了持久化之后，下一次存盘就把一周的样本写成零。现在"开"是续上、采纳保留证据、
  恢复默认才真的删盘。
  Self-learning no longer forgets when the switch is toggled or a suggestion adopted.

### 其它 / Other

- 读学习档案失败（杀毒软件占用）不再被当成"文件损坏"改名 `.bak`；只有 magic/长度/CRC
  不符才改名。
- 拖动距离用 64 位计算（32 位构建原先可能溢出）。
- 退出时先停挂起看门狗，避免给正常退出写一份假死锁报告。
- **版本说明加了行数上限**：大版本 ≤ 5 行、小版本 ≤ 3 行，由单测守着。

## 2.5.1 — 2026-11-29

> 修 issue #4（Win7 睡眠唤醒后退出）、学习模式的算法重做、自启子菜单、单实例唤回。

### 修复 / Fixed

- **Win7 上睡眠唤醒后程序直接退出**（issue #4，2.4/2.4.2/2.5.0 都中，2.1.2 没有）。
  卡死看门狗用 `GetTickCount64` 量心跳，而这个时钟**把睡眠时间也算进去**：合盖两小时
  再唤醒，心跳差值就是 7200 秒，远超 10 秒门槛，于是它认定"进程卡死两小时"，去写
  内存转储——Win7 的 `dbghelp.dll` 在写转储时自己访问冲突，把整个进程带走。用户看到的
  "报错、退出"，其实是**诊断功能自己崩了**；报告里剩下的那个异常是 dbghelp 的，
  真正的第一现场被吃掉了。
  现在三道闸，任一道都能挡住：① 窗口能应答 `WM_NULL` 就不算卡死（睡眠唤醒后 UI 线程
  是活的）；② 差值超过门槛 10 倍直接视为"时间跳变"（睡眠 / 手动改表 / 夏令时），
  重置基线不写包；③ `MiniDumpWriteDump` 外面包 `__try`，转储失败只丢转储，不再丢进程。
  A sleeping laptop used to look exactly like a wedged process: the heartbeat clock
  counts time spent asleep, so two hours of sleep read as two hours of hang, and the
  dump written for it crashed the process on Windows 7. Three guards now separate
  "asleep" from "stuck", and a failing dump can no longer take the program with it.
- **自学习现在记得住**：以前重启就清零，"学了一周"其实只是"这次开机学了多久"。现在把
  两张直方图存到 `%LOCALAPPDATA%\MouseMend\profile.dat`（约 28 KB，退出时和每十分钟各写
  一次），下次启动直接接着用。写盘是"先写临时文件再改名"，断电或崩溃最多丢掉上一次之后
  的样本，不会把已有数据写坏；文件损坏时**改名成 `.bak` 留着**，绝不静默删除——那是你的
  鼠标出问题的唯一证据。**学习开关关闭时不读不写**，关掉就是真的不收集。
  Self-learning survives a restart: the two histograms are saved to
  `%LOCALAPPDATA%\MouseMend\profile.dat` and picked up again next time. The write
  is a rename over the old file, a damaged file is kept as `.bak` instead of being
  deleted, and nothing is collected while the feature is off.
- **诊断包明说它带着程序名**：报告里每行点击都写着当时前台程序的 exe 文件名（上一版
  加了这一列，但 README 与包内的 `README.txt` 还写着"不含进程名"）。隐私说明现在与
  实际内容一致，并解释了为什么带它——没有程序名，作者无法判断这次拦截发生在哪个软件里。
  The exported bundle now says what it actually contains, including the program name
  that makes a report useful.

### 新增 / Added

- **开机自启有了下级菜单：「开机时打开主窗体」**（默认勾选）。取消勾选后，Windows 开机
  启动时只在托盘里待着，不弹窗；**手动双击 exe 仍然会打开窗口**——两者靠注册表启动项里
  的 `--autostart` 参数区分，不靠猜。子菜单只在「开机自动启动」被勾选时才出现：程序都不
  随系统启动，"启动时要不要开窗"就没有对象。关掉自启**不会**重置这个选择。
  Autostart gained a child item: "open the window at start-up" (on by default).
  Uncheck it and a logon start stays in the tray; double-clicking the exe still
  opens the window. The child only appears while autostart is on.

### 兼容性 / Compatibility

- **明确支持 Windows 7 SP1 及以上**，并且这件事现在有编译期保障：三个工程都按
  `_WIN32_WINNT=0x0601` 编译，用了 Win8+ 的 API 是**编译错误**而不是用户机器上的崩溃。
  打开这个开关当场抓到一处隐藏用法（`QUNS_APP`，Win8 才有的通知状态枚举），已改成数值
  比较并说明原因。已核实的其余条件：PE 子系统版本 **6.00**（Win7 不加载 6.02+）、
  只依赖 `kernel32/user32/gdi32/comdlg32/advapi32/shell32/comctl32`、216 个导入函数里
  没有 Win8 之后的、CRT 静态链接（干净 Win7 无需 UCRT 更新）。README 的平台徽标与
  「系统要求」同步改成 Windows 7 | 10 | 11。
  Windows 7 SP1+ is now a stated, enforced target: the projects compile against
  the Windows 7 headers, so a newer API is a build error rather than a crash on
  someone else's machine.

### 改动 / Changed

- **自学习的建议改成"只升不降，且不许吃掉双击"**。原来的规则只看被拦下的点击，所以样本
  天然偏向"阈值太高"，算出来的建议只会往下走；现在每一次物理按下都记，按**上一次按下
  按了多久**分成两类（几毫秒 = 触点弹跳，几十毫秒以上 = 人按的）。建议值取在两堵墙之间：
  要盖住 99% 的弹跳，又不得超过你**最快的一次真实点击**的 40%。**两堵墙合拢时就不给
  建议**——那不是算法失败，是这只鼠标已经没有安全阈值了。
  它现在不会把 50 ms 改成 25 ms，也不会因为你点了两下快一点就变成一个吞双击的设置。
  Self-learning now samples every press and keeps chatter and deliberate clicks apart
  by how long the previous press was held. A suggestion may only raise the threshold,
  and never past 40% of your fastest real click; when those two limits meet, it says
  nothing instead of guessing.

### 更正 / Docs

- `context_filter.h` 的"2 秒轮询"改成事实（`CONTEXT_POLL_MS` = 300 ms）；
  `signal_ring.h` 里"无论拦不拦都采"的注释与代码矛盾，改成"只采被拦的"并写清
  两种设计为什么来回换过——一条直方图装不下两种分布。

## 2.5.0 — 2026-11-28

> 另外两项属于内部改善，用户看不到，故不单列：`language.c` 的版本说明表加了
> 「发版必须同步」的注释；状态灯的缝隙改为「视觉上分开、命中归左边块」。

### 新增 / Added

- **状态灯改成单击展开**：以前鼠标滑过哪块就展开哪块。实际用起来"追不上"——块的左边缘
  是前面所有块的宽度之和，鼠标一靠近，目标就被推着走；暂停时倒计时还会让宽度跟着数字
  抖，指针下面的块会自己换。现在鼠标滑过只把那一块的字符点亮，**点一下才展开**，再点
  一下收回总览；悬停提示会写清点下去会发生什么。暂停期间的剩余时间按最长格式预留宽度，
  整段倒计时里这条色块不会动一个像素。**点别的控件、或把窗口收进托盘，都会自动回到总览**，
  不用再点回去；只有点进三个文字窗格和测试区不算（那还是"在看同一件事"）。
  The status strip opens on click instead of on hover. Hovering only brightens the
  character, so the row never moves under the pointer; the tip says what a click
  will do, and the paused countdown keeps a reserved width so nothing shifts while
  it counts. It folds back to the verdict when you click another control or put the
  window away, so it never stays open by accident.
- **暂停过滤可以选择时长**：原来是写死的 5 分钟——想立刻试一个设置时嫌久，看一段过场
  动画时嫌短。现在托盘菜单的「暂停过滤」是一个子菜单：暂停时顶部有「恢复过滤」，下面是
  5 / 10 / 30 分钟和「自定义…」。自定义范围 **1–720 分钟**（最长 12 小时），走与「设置
  拦截时长」同一个输入框——空串、小数、带字母、越界值都拒绝。
  暂停时窗口顶部第一个色块变琥珀色并显示 `已暂停 · 剩余 4:32`，逐秒减少。
  Filtering pause now takes a duration: 5 / 10 / 30 minutes or a custom value
  from 1 to 720, instead of a hard-coded five. The verdict block turns amber and
  counts down while paused.
- **诊断包补五行运行时状态**：`context_paused` / `pause_left_ms` / `advice_count` /
  `foreground` / `caps`。`--diagnose` 是启动开关，在引擎起来之前执行，这类信息它结构性地
  拿不到——所以「配了为什么没生效」以前只能靠猜。
  The exported bundle now carries the live state that `--diagnose` cannot see.
- **测试日志可以只看一个按键了**：筛选从「自动 + 左/中/右」变成「全部 + 左/中/右/侧一/侧二」，
  六个开关排成一行。**选「中」也能看到滚轮**——滚轮就是中键压下去换了个方向，以前选了
  "中键"却看不见任何滚动，是最别扭的一处。判定引擎没变，中键仍然把三个键分开算，
  这只是显示层的合并。六个开关没有让窗口变宽：实测英文最宽的一档合计 217 DLU、可用 230。
  The log can be filtered by any of the five buttons, and "middle" now includes the
  wheel - it is the same physical control. The row of six fits without widening the
  window.
- **拦截记录能看出是哪个程序了**：每行在时间后面多一列程序名
  （`14:32:01.234  chrome.exe  left  pressed  threshold=50ms`），取不到时写 `-`，
  五列始终对齐。文件名第一次可能出现中文，所以新建的文件带 UTF-8 BOM，Excel 不乱码。
  顺手把「历史目录」改叫「拦截记录」、「清空记录」改叫「清空显示」——**它只清窗口，
  不删磁盘上的文件**，这一点现在按钮和悬停提示都会说明。诊断包的最近事件表也补了
  同一列，以后发过来的报告能直接看出是在哪个软件里点的。
  The blocked-clicks log now names the program each click was in, and the exported
  report gained the same column. "Clear log" became "Clear view", because the files
  on disk were never deleted and the label promised more than it did.
- **窗口可以置顶了**：鼠标移到状态灯右边那块空白上会浮出一行「右键试试」，右键就有
  「窗口置顶」。勾上之后窗口一直压在其他窗口上面，方便一边看日志一边操作别的软件；
  它是窗口状态，不是设置，退出程序后不会保留。**这块空白平时什么都不画，窗口宽度没有变。**
  Hover the empty space right of the status strip and it says "Right-click here";
  right-click gives you "Always on top". Nothing is drawn there otherwise, and the
  window is not any wider.
- **底排多了一个「设置」**：设置窗体还在做，点它会在状态栏说明这一点，不会弹框挡住你。
  The Settings button is a placeholder and says so in the status bar.
- **右下角的「自检」换成了实时日志**：以前那块文本是诊断包的一份副本，导诊断包就能拿到，
  摆在窗口里只是占地方。现在这里是**真实时日志**：你在任何一个程序里的点击都会进来，
  按程序分段（`—— chrome.exe ——`），每行写时间、哪个键、与上一次的间隔、按住多久、
  以及引擎的判定——**和上面两块表是同一套列**。按住时间由按下与松开两个真实时间戳相减，
  松开没来就写 `>2000`（下界，不是估计值）。测试区上方那块仍然只记测试区里的点击，
  两者分工不同。**「刷新」按钮随之取消**（它只刷新那块自检）；「清空记录」会把实时日志
  一起清空，等于从头开始。
  The self check pane is now a live log of clicks in every program, grouped by
  program, with the same five columns as the panes above it. The refresh button is
  gone with the pane it served.
- **测试区会给侧键和滚轮画圈了**：以前侧键和滚轮按下去**什么标记都没有**（空白灰圈），
  滚轮甚至根本不画圈。现在侧一/侧二各有自己的颜色和文字，上下滚动分别显示「上」「下」——
  方向来自事件本身的 delta，因为上滚和下滚是同一个按键。横向滚轮显示「横」，
  不给它左右箭头：那会和左右键的标记撞。
  The test area now marks side buttons and the wheel; a scroll says which way it went.

## 2.4.2 — 2026-11-27

### 新增 / Added

- **窗口底部新增状态栏**：默认高度的原生状态栏，两格。第一格回答一个此前在界面上
  完全看不到的问题——**当前前台程序正在被拦截还是被排除**
  （`已拦截：chrome.exe` / `已排除：chrome.exe` / `本程序窗口` / `等待前台程序`）。
  第二格暂时留空，用来放事件提示；后续新增的窗体共用同一套布局。
  对话框高度从 299 DLU 增加到 311 DLU，**现有控件一个坐标都没有动**——挤压布局要
  重排状态条、图表、两个文字窗格和四个按钮，那才是真正容易做坏的地方。
  A native status bar at the bottom of the check-up window. Its first column
  reports the one decision that had no visible answer before: whether the
  program in front is being intercepted or exempted. The dialog grew by 12 DLU
  and no existing control moved.
- **状态栏第二格接入消息通道**：钩子被系统丢弃后自动恢复、配置写盘失败这两件事，
  会在这里留一行文字（8 秒 / 10 秒后自动消失），气泡仍然只在第一次出现。同一句话
  30 秒内重复不刷新，所以看门狗反复触发也不会一直闪。
  消息存在应用层而不是窗口里：动作发生在 `main.c`，那时体检窗口可能根本没开；任何
  打开的窗口在下次刷新时自己取走。也**不播报「已保存」**——滑块每拖一次就保存一次，
  那样状态栏会变成滚动字幕。
  A notice channel in the second status bar column. Hook recoveries and failed
  saves leave a line that expires on its own, throttled so a watchdog that
  trips repeatedly does not blink.
- **学习建议生成后不再只能靠右键菜单发现**：建议此前只在托盘菜单里被动展示，用户不
  右键就永远不知道有东西可采纳。现在体检窗口刷新时统计一次「可采纳建议数」，数量
  **发生变化**时在状态栏留一行（`有 2 项阈值建议可在托盘菜单采纳`，10 秒），同一数量
  不重复。
  **只统计菜单实际显示的三个键**：X1/X2 的采样和建议是真实的，但菜单不渲染、采用时
  也会跳过它们，数进去等于让用户去找一个不存在的东西。
  Learning advice is counted on each refresh and announced when the count
  changes, so a user who never opens the tray menu still learns there is
  something to adopt. Side buttons are excluded on purpose.
- **名单项只显示文件名，同名不同路径分不出来**：点哪个删除只能靠猜。现在显示完整
  路径，过长时**在中间**省略（`C:\Users\…\bin\app.exe`）。
  **不能在末尾省略**——菜单本来就是从右边裁剪，而文件名正好在右边，那样会把唯一
  能区分的信息裁掉。
  Tray list entries now show the full path, shortened in the middle when long,
  so two rules with the same file name are distinguishable.

### 修复 / Fixed

- **认不出的前台程序会继承上一个程序的判定**：`OpenProcess` 失败时（提权进程、受保护
  进程）上下文线程保留了上一次发布的槽，于是新程序被套用了旧程序的结论——两个方向
  都错，而且界面上没有任何提示。现在发布 `pid = 0` 且「不豁免」，过滤器保持拦截状态。
  代价是这类程序即使被用户手动排除也会被拦；影响面很小（它们几乎没有鼠标交互需求），
  方向与项目其他部分一致：宁可多拦，不可漏拦。
  When the foreground program could not be identified, the previous program's
  verdict was silently applied to it. The slot is now published as "not exempt"
  with pid 0, which keeps the filter armed.

### 验证 / Verified

四配置 Rebuild（含 `/analyze`）0 error 0 warning；单测 x64 / x86 **3402 / 0**；
`audit_printf.py` **PROBLEMS: none**；`e2e` / `diagnose` 各 0 failure；
`stuck_key` 同日真跑通过（`released latency 1 ms`），发版当时因会话锁定 SKIP，如实记录。
真机截图确认状态栏贴底、高 22 px、第一格显示 `已拦截：msedge.exe`，且现有布局未被挤动。

## 2.4.1 — 2026-11-26

### 变更 / Changed

- **状态行重做为「状态灯」色块条**：一个自绘控件里画五个无边框直角色块——主状态
  「鼠标防护中 / 异常」，后面是 `钩` / `学` / `名` / `志`。五个块各有自己的色相
  （绿 / 蓝 / 紫 / 橙 / 青），底色始终全亮度，收起时只显示一个 35% 白的单字；
  鼠标移上去 100ms 线性向右展开成完整文字，其余保持正方形，移开后回到第一个块展开。
  收起是瞬时的，所以展开过程中只有右边界在动。
  The status row is now a strip of five square status-light blocks, one per
  module, each with its own hue. The block under the pointer opens strictly to
  the right in 100 ms, and the first block stays open at rest.

### 修复 / Fixed

- **自学习会把正常的快双击学成「该拦」**：原来把所有 64ms 内的按下都计入直方图，
  一次 55ms 的正常双击（当前阈值 50ms，本来放行）会把建议推到 56，采纳后那批双击
  开始被吞。现在只采**确实被拦下**的按下——用户丢了点击，才是需要调整的证据。
  Self-learning now samples only presses that were actually blocked. Sampling
  every fast press could advise raising the threshold until a working double
  click started being swallowed.
- **「采用建议」可以绕过 ±50% 限幅**：建议是提前算好缓存的，用户随后手动改阈值不会
  触发重算，于是一条按 100ms 算出的建议能被套到 5ms 的阈值上。现在采用时按当前阈值
  重新限幅。
  The ±50% guard is re-applied at adoption time against the threshold in force
  now, not the one that was in force when the advice was computed.
- **「采用」会悄悄改掉菜单里看不见的 X1 / X2 侧键**：现在只作用于菜单显示的三个键。
- **建议等于当前阈值时仍然可点**：点下去什么都不变，样本却被清零，还提示「已采用」。
  这种情况现在不再产生建议。
- **迁移来的旧排除规则重启后消失**：迁移只改了内存、没有落盘，而「已迁移」标记已经
  写死，用户下次启动名单和模式双双丢失。现在迁移后立即保存。
  Migrated rules were written to memory only; they are now persisted immediately.
- **白名单为空时切到白名单模式会静默关闭全部过滤**：现在先弹确认，说明后果。
- **名单已满仍可点「添加程序…」**：现在满 16 个时该项直接置灰，不用先找 exe 再被告知。
- **名单子菜单的单选勾按「只要不是全部程序」显示**：白名单生效时，黑名单子菜单标题
  写着「未启用」，里面的单选却是选中的。现在按本名单是否为当前模式显示。
- **添加成功的提示不带程序名**：现在提示「已把 chrome.exe 添加到黑名单」。
- **添加规则后 400ms 才落盘**：这个防抖是给滑块拖动用的，菜单动作丢了不划算。
  现在与删除一致，立即写盘。

### 验证 / Verified

四配置 Rebuild（含 `/analyze`）0 error 0 warning；单测 x64 / x86 **3336 / 0**；
`audit_printf.py` 全部调用点 0 问题；`e2e` / `diagnose` / `stuck_key` 各 0 failure。

## 2.4.0 — 2026-11-26

### 新增 / Added

- **自学习阈值（默认关闭，只给建议不自动修改）** —— 打开后，程序统计每个按键
  「被阈值判为抖动」时的真实间隔，用 P80 分位数给出建议值。建议要用户从托盘菜单里
  点「采用全部学习建议」才会写进阈值，且限制在当前值的 ±50% 以内、1–200 ms。
  采样与判定同源（都用 `elapsed_ms`），所以在钩子里只做两次原子自增，不查盘、不加锁。
  **It never changes a threshold on its own; suggestions need one explicit click.**
- **排除指定程序 / 临时暂停** —— 托盘 → 高级 → 「排除当前程序」把最近一次的前台程序
  加入排除表，之后在该程序里完全不去抖；规则写进注册表，重启后保留。
  「暂停过滤 5 分钟」是临时动作，退出即失效。前台程序名由一条 2 秒轮询的后台线程解析
  （`OpenProcess` 只在后台线程），钩子里只读一个原子整数。
- 托盘菜单新增学习建议与样本数显示；「排除当前程序」与「暂停过滤」同样在高级子菜单。

### 变更 / Changed

- 引擎新增 `debounce_process_event_ex_suppressed()`：被排除/暂停时事件仍然完整走一遍判定，
  只是所有拦截都变成放行，`system_down` / `isBlocked` 与实际送达系统的事件保持一致。
  原 `debounce_process_event_ex()` 行为不变。
- **托盘一级菜单重排**：「开机自启」移进「高级」，原位置换成三个母菜单
  **自学习 / 白名单 / 黑名单**，一级只多两行。三个子菜单里都能看到当前状态与已添加的程序。
- **白名单与黑名单互斥**（三选一）：全部拦截 / 只在白名单程序里拦截 / 黑名单程序不拦截。
  用单一枚举而不是两个开关，从数据结构上排除「两个都开」的矛盾状态。
  Whitelist and blacklist are mutually exclusive modes; a single enum makes the
  contradictory "both on" state impossible to represent.
- **添加程序走系统文件选择框**，记录完整路径；本程序自身不能被添加；同一程序不能同时
  出现在两个名单；名单上限 16 个。
- **系统进程不会被误加**：`csrss.exe` / `lsass.exe` / `winlogon.exe` 这类永远不会出现在前台的
  进程会被直接拒绝并说明原因；`explorer.exe` / `ApplicationFrameHost.exe` 等外壳与 UWP 宿主
  允许添加，但会先提示「一条规则影响一整片场景」。
  Processes that can never own a foreground window are refused; shell and UWP
  hosts are allowed after a warning about how much one rule covers.
- 旧版本的「排除列表」（`ExcludedExes`，纯文件名）在首次启动时**自动迁移**为黑名单规则
  （`*\explorer.exe` 形式），原有排除行为保持不变；迁移只执行一次，旧键保留以便回退。
- 顺带清理：补上 `trace_log.c/.h` 在工程 filters 里的历史缺口。

### 重构 / Refactored

- **`WM_COMMAND` 从 305 行一条链拆成四个处理函数**（菜单 / 按键参数 / 名单 / 学习），
  由一个新增的纯逻辑分类器按 ID 空间分组。区间判定原先散在这条链的中段，现在集中在一处，
  且每条区间都带上界——不带上界会把所有更大的 ID 吸进同一组，然后被解码函数静默拒绝。
  新增菜单项从此只改一个函数，不再需要在 305 行里找位置。
  `WM_COMMAND` was a single 305-line chain covering four unrelated features; it is now
  four handlers behind a pure classifier.
- **自学习子菜单收窄为 3 列**：`键名 / 当前→建议 / 样本数`。去掉单位文字与保持时长，
  但**保留建议值本身**——打开这个子菜单只问一件事「该不该点采用」，没有建议值就无法判断。
- **自学习模块不再认识引擎**：启动时收一个阈值回调，不再持有 `DebounceManager *`。
  引擎改字段名时学习模块不用动，也不会因为调了加锁接口而与钩子线程抢锁。
- **新增能力健康自检**：钩子 / 学习 / 名单 / 日志四项各判「关闭 / 正常 / 尚未观测 / 停摆」，
  原先只有一个「防护正常」，模块在背后静默死掉时照样显示正常——这一行就是为了让那种状态
  变成可见事实。
- **状态行改为「状态灯」色块条**：一个 `SS_OWNERDRAW` 控件里画五个无边框直角色块，
  最左是主状态，右边依次是 `钩` / `学` / `名` / `志`。高度与右侧「版本说明」按钮一致
  （`y=5 h=11`），没有圆角也没有描边。
  - **静止**：五个正方形。底色只有 20% 亮度（灯灭），方块里一个字用 45% 白——淡到不
    抢眼，但看得出是哪一块。
  - **悬停**：那一块宽度与亮度一起渐变，展开到放得下完整文字（`钩子 正常`），其余四块
    收回正方形；移开全部收起。
  - **动画**：宽度和亮度都是「每帧走完剩余距离的 14%」，不是定时插值。指针快速划过时
    从当前位置改道，既不重启动画也不抖动；2 px 的块间隙不属于任何人，扫过时自然收起。
  - 主块文字随状态变：`鼠标防护中`（绿）或 `鼠标防护异常`（红）。
  - 五个块放在**一个控件**里而不是五个：动画每帧都改宽度，五个窗口就是每帧五次
    `SetWindowPos`，而它们之间一像素的偏差看起来就是「永远对不齐」。
  - **实现坑**：`SS_OWNERDRAW` 的静态控件默认对鼠标透明（`WM_NCHITTEST` 返回
    `HTTRANSPARENT`），不加 `SS_NOTIFY` 永远收不到 `WM_MOUSEMOVE`，所有块会一直不动。
  The status row is a strip of five square status-light blocks in a single
  owner-draw control: dim lamp-like squares at rest, and the block under the
  pointer fades brighter and grows until its caption fits. Width and brightness
  approach their target by a fixed fraction per frame, so a pointer sweeping
  across the strip re-targets mid-animation instead of restarting.
- **修复状态行每 400 ms 闪一下**：这一行原来无条件 `SetDlgItemTextW`，即使文字没变也让静态
  控件擦除并重绘整行。现在只在文本真正变化时写入。这是那个"隔几秒闪一下"的根因。
  The status line was rewritten every 400 ms whether or not it had changed,
  which made the static control repaint itself four times a second.

### 修复 / Fixed

- **打开托盘右键菜单会闪退** —— 自学习默认关闭，服务从未启动，但菜单仍去读取它，
  在一个从未初始化的临界区上进入，访问冲突（`0xC0000005`, `ntdll`）。
  现在服务区分「从未初始化」与「已停止」：临界区只初始化一次、永不删除，
  未启动时读取直接返回空建议。退出与恢复默认路径同样加固。
  Opening the tray menu could crash when self-learning had never been enabled;
  the service is now safe to read, stop and reset before it was ever started.
- **体检窗口开着时，点「添加程序」像没反应** —— 文件对话框确实弹了，但它和体检窗口
  同属隐藏主窗口的子级，被压在体检窗口下面。现在所有对话框优先以可见窗口为 owner，
  对话框居中在体检窗口上，并把体检窗口置为模态。
  The file dialog used to open *behind* the check-up window because both were owned
  by the same hidden tray window; dialogs now prefer the visible window as owner.
- **改了名单却要切换窗口才生效** —— 前台轮询按 pid 短路，同一个窗口内编辑名单不会
  重新判定，用户加完程序回到原窗口发现完全没变。现在按「pid + 策略版本号」判断，
  任何名单或模式改动都会立即作废缓存；轮询周期也从 2 秒收紧到 300 毫秒。
  Editing a list took effect only after switching to another window and back; the
  polling thread now also watches a policy revision, so changes apply immediately.
- **「采用全部学习建议」在样本分散时点了没反应** —— 可用状态按三个键的样本**总和**
  判断，总和够而单个键都不够时，入口可点却没有任何建议可加。改为「至少一个键有建议」。
  The adopt entry was enabled by the total sample count instead of per-button
  readiness, so it could be clickable while every button was still below the minimum.
- **子菜单的「(未启用)」只在全部程序模式下才出现** —— 白名单生效时，黑名单子菜单
  看起来仍然启用。现在按「该模式是否就是当前模式」标注。
  A submenu was marked inactive only in "all programs" mode, so the blacklist looked
  active while the whitelist was the one in force.
- **自学习一直显示「样本不足」** —— 三个问题叠在一起：
  ① 采样只记「已经被阈值拦下」的按下。抖动间隔比当前阈值长时（例如开关抖 60 ms、
     阈值 50 ms）永远学不到，而这种情况恰恰最需要建议。
  ② 学习线程等「空闲 300 ms」才重算。用户连续抖动测试时这个空闲永远不会到来，
     样本在涨但菜单一直不刷新，看起来就是零。
  ③ 学习关闭时也显示「样本不足」，让人以为正在等样本。
  现在采样改用固定的 64 ms 窗口，与当前阈值无关；改成样本一增长就重算；
  关闭时显示「开启后开始采样」，开启时显示「样本：左 N / 右 N / 中 N（需 32）」。
  `GetTickCount64` 的粒度约 15.6 ms，间隔 0（同一时钟刻内的两次按下）是最确定的
  抖动，现在也计入样本。
  Self-learning kept reporting "not enough samples": it only recorded presses the
  threshold had already rejected (so chatter wider than the threshold could never be
  learned), it waited for a 300 ms quiet window that continuous testing never
  produced, and it said "not enough samples" even when sampling was off.

### 新增 / Added

- **一键规则当前程序**：名单子菜单里直接出现「不拦截 chrome.exe」/「只对 chrome.exe 生效」，
  不用再去文件对话框里找 exe。若当前是「全部程序」模式，点击后会自动切到对应模式——
  否则配置出来的规则不会生效。
  One-click rule for the program that was just in front; the mode follows the click.
- **空白名单会明说后果**：白名单模式且名单为空时，子菜单显示「名单为空：所有程序都不拦截」。
- **暂停状态可见可撤销**：暂停后菜单项变成「恢复过滤（已暂停）」，再点一次立即恢复。
- **采用学习建议后给出反馈**：托盘气泡显示「已采用学习建议：左 40 ms, 右 55 ms」，
  同时清空产生这些建议的样本，避免同一建议反复出现。
- **合成建议行显示样本数**：`左 50 → 40 ms（32 样本）`，用户能判断可信度。

### 验证 / Verified

Debug / Release × x64 / x86 全量构建零告警（含 `/analyze`）；单测 **3327** 条通过
（x64 与 x86 各一次）；`audit_printf.py` 164 个调用点无问题；`e2e` / `diagnose` /
`stuck_key` 各 0 failure。正式版 exe 仍不含 `MouseMend-trace` 字符串。
真机截图验证三种状态：五个收起方块、主块展开「鼠标防护中」、钩子块展开「钩子 正常」，
其余四块保持正方形。

## 2.3.0 — 2026-11-26

### 修复 / Fixed

- **"按键粘住鼠标"的真正原因（这次的主问题）** —— 智能拖拽扣住一次松手之后，
  如果紧接着又来一个"按下"，旧代码会把它吞掉，再连同松手一起补发 **UP + DOWN**。
  对抖动的开关来说，那个"按下"就是抖动本身；一旦它后面没有对应的松开，系统就被
  **重新按住**，鼠标一动窗口就跟着走，直到再点一次才解开。问题机器上的日志证实了
  这一点：每一次扣留后面都跟着一对注入的 UP + DOWN。
  现在**重放已删除**：扣留期间到来的按下直接拦下，定时器只补发一个 UP，
  没有任何路径会替用户按下按键。
- **被扣住的松手可能永远丢失** —— 补发定时器空闲时会把自已关掉，却没有同时告诉
  引擎"不能再扣留"。任何超过 15 ms 的长按拖拽都会踩中：松手被吞、没人补发、
  左键永久按下。现在定时器自停会一并关闭扣留能力，松手判定之前也会重新武装定时器。
- **普通鼠标的松手不再被延迟** —— 扣留延迟默认从 20 ms 改为 **0（关闭）**。实测：
  一颗在松手瞬间抖动的开关，每次拖拽都要多跟 22–79 ms（补发走 `WM_TIMER`，
  鼠标持续移动时会被饿住）；而扣留对"抖动只发生在松手瞬间"的开关买不到任何东西。
  A release is never held back unless the user asks for it: the default is now 0,
  the replay of the press is gone, and a held release can no longer be lost.

### 变更 / Changed

- 菜单：松手延迟新增 **关闭** 档（关闭 / 20 / 40 / 80）。
- 迁移：注册表里的 `50` 与 `20` 都按"旧默认值"处理，落到 0；`40` / `80` 保持不变。

### 新增 / Added

- **自测版独立成子项目** `tools/MouseMendTrace`：与正式版编译**同一套源码**，只多一个
  `MOUSEMEND_TRACE` 宏，输出到 `tools/bin/`。正式版里不含任何追踪代码（已用字符串
  检查守住：`bin` 里搜不到 `MouseMend-trace`）。**自测版只用于内部复现，不对外发布。**
  记录内容：每个按键事件与判定、鼠标轨迹（10 ms 采样，带前台窗口矩形与捕获窗口）、
  我们自己的每一次注入、钩子与定时器的生命周期。

### 验证 / Verified

Debug / Release × x64 / x86 全量构建零告警（含 `/analyze`）；单测 2756 条通过；
`e2e` 与 `diagnose` 各 0 failure。自测版在问题机器上复核：44 个按键事件全部放行、
0 次扣留、0 次注入，松手后窗口不再跟随。

---

## 2.2.2 — 2026-11-25

### 修复 / Fixed

- **左键"粘连"（这次的主要问题）** —— 智能拖拽原来用「按得久 **或** 移动超过
  5 像素」判断拖拽，两条只要中一条就把松手扣住 50 ms 再补发。**这 50 ms 里系统
  仍然认为左键是按下的**，于是手一动就会拖动窗口、拉长文字选区，一次普通单击被
  感受成长按。
  现在改成**两个条件都满足**才算拖拽（按得久 **而且** 移动过），普通点击立即放行，
  系统不会停留在"按键还按着"的状态。默认扣留时间同时从 50 ms 降到 **20 ms**，
  真实拖拽结束时的尾巴也缩短到几乎察觉不到；预设改为 20 / 40 / 80 ms。
  A release is only held back when the press was long **and** moved. It used to be
  "either one", which charged every ordinary click that drifted a few pixels with
  50 ms of the button staying down - the window kept following the cursor and the
  text kept selecting. The default hold is now 20 ms.
- **测试** —— 五处断言按新判据更新（长按不动、短按移动都不再算拖拽），并新增
  "长按且移动才算拖拽"的用例。这是**有意的行为变更**，不是把测试改到通过。

### 说明 / Notes

- **旧的 50 ms 会被一次性迁到 20 ms。** 2.2.2 之前每次保存都会把 `ReleaseDelay`
  写进注册表，所以存着 50 的机器基本都是"旧默认值"，不是用户的主动选择；而它正是
  拖完窗口还要多跟 50 ms 的原因。启动时读到 50 就按新默认处理，40 / 80 保持不动
  （那两个只能是用户自己选的）。改在菜单里改，随时可以再改回去。
  A stored 50 ms is migrated to 20 ms once: the old build wrote the default on
  every save, so 50 says nothing about intent. 40 and 80 are left alone.

### 验证 / Verified

Debug / Release × x64 / x86 全量构建零告警（含 `/analyze`）；单测 2713 条通过；
`e2e` 与 `diagnose` 各 0 failure。

---

## 2.2.1 — 2026-11-25

### 改进 / Changed

- **点击光环重画** —— 离屏双缓冲（原来直接画在窗口上，每帧都能看到"擦掉再画"的撕裂）、
  60 帧（原来 30）、半径缓出、笔宽由粗变细（原来恒定 3px，所以看起来是"点下去细圈、放大变粗圈"）、
  淡向背景色而不是纯白（高对比度主题下原来会"凭空消失"）。圆心加了一个字：左 / 中 / 右
  （英文 L / M / R），跟着一起淡入淡出 —— 只靠颜色区分按键，对色弱用户等于没有提示。
  The ring is redrawn: off-screen buffer, 60 fps, eased growth, a pen that thins as
  it travels, and a fade into the background. A single letter sits in the middle.
- **日志框重新可以复制** —— 每次写入后强制 `EM_SETSEL 0,0`，正在拖的选区每 100 毫秒被清一次。
- **按钮位置** —— 「版本说明」移到状态行、「判定说明」移到日志表头行，都是普通按钮，与左侧文字同一行、
  只比文字高一点，取代原来那个自绘圆点。
- **测试区字体** —— 自绘控件拿到的是系统默认字体，与周围标签不是一套，改为跟随对话框字体。
- **输入框布局** —— 「取消」右边缘与输入框对齐（原来超出 10 像素）。

### 修复 / Fixed

- **诊断包泄露身份** —— `report.txt` 里原来有 `exe`、`log_dir`、崩溃模块的完整路径，路径里带 Windows
  用户名。现在只写文件名和位置类别。包内说明的隐私段落同步改正。
  The report no longer carries a user name or a full path.
- **同秒导出互相覆盖** —— 文件名只到秒且 `CREATE_ALWAYS`，一秒内导出两次会互相覆盖，现在加数字后缀。
- **诊断包半截** —— 直接写最终文件名，崩在写一半会留下打不开的 zip，还会把保留的旧包挤掉。
  改为先写 `.part`，完整后再原子改名。
- **拦截日志写入** —— 每条都重建目录、查属性、开关文件，200 毫秒内最多 16 条全压在钩子线程上。
  改为整批一次打开。
- **看门狗冷却期仍在累积证据** —— 冷却一结束必然立刻再重装一次钩子。
- **只读日志框吞掉 Tab** —— 多行 EDIT 带 `WS_TABSTOP`，键盘用户按进去出不来。
- **自检报告构建时机** —— 原来在窗口显示前同步装探针钩子、写注册表，改为窗口出来后再说。

### 说明 / Notes

- 版本说明窗口改为「新的在上面」，并补上 2.2.0 与 2.2.1 —— 之前只写到 2.1.4，所以看起来和版本号对不上。

### 验证 / Verified

Debug / Release × x64 / x86 全量构建零告警（含 `/analyze`）；单测 2705 条通过；`e2e` 与 `diagnose`
各 0 failure；光环逐帧截图核对（左/中/右，中英文）；解开诊断包确认 `exe : MouseMend-x64.exe (other)`；
同一秒导出两次得到两个文件。

---

## 2.2.0 — 2026-11-25

### 新增 / Added

- **判定说明** —— 测试日志分组右上角加了一个圆形「!」，点开是判定列每个取值的完整解释：
  通过、通过+补发、程序模拟、推迟松手、四种拦截、此键未防护、滚轮无位移。窗口里以前
  只显示这些词，没有任何地方说明它们的意思。
  The verdict column is now explained: a round "!" beside the log header opens a
  glossary of every value it can show.
- **版本说明** —— 已拦截的误触分组右上角加了「版本说明」，列出 2.0.0 以来每个公开版本
  修了什么，并注明 2.1.0 / 2.1.1 是内部版本、没有发布。
  A "Versions" button lists what each published release fixed.

### 说明 / Notes

两个窗体共用一套模板：正文放在只读编辑框里，长文可以滚动、可以选中复制，跟随界面语言。

### 验证 / Verified

Debug 与 Release × x64 / x86 全量构建零告警（含 `/analyze`）；单测通过；`e2e` 与
`diagnose` 冒烟各 0 failure；两个窗体逐屏截图核对（中英文标题、换行、圆形按钮渲染）。

---

## 2.1.4 — 2026-11-25

### 修复 / Fixed

- **松手送不出去时不再静默** —— 当前窗口以管理员身份运行时，Windows 不允许普通权限的
  程序向它发送输入，`SendInput` 返回 0，那一次松手就丢了。以前没有任何地方记录，
  用户只觉得"这次拖拽结束得有点晚"，报告里也一切正常。现在会计数、写进诊断报告
  （`inject_fail`），并在**每次运行只提示一次**。
  A release that never reaches the system is now counted, reported and mentioned
  once. Until now it was indistinguishable from the program doing nothing wrong.

- **测试里的一条假通过** —— `stuck_key.ps1` 用 `SendInput` 造输入，而产品刻意忽略注入
  事件，所以它测的那条路径**根本没有产品参与**，断言永远成立。改为验证一条真实且
  重要的性质：**注入的输入必须原样通过**（否则远程桌面用户的所有点击都会被当成本地
  点击去抖，鼠标会变粘）。延迟松手本身改由单元测试覆盖 —— 注入出口可替换，测试直接
  断言 `UP → DOWN(原坐标)` 的顺序与坐标，**不再真的点桌面**。

### 变更 / Changed

- 单元测试现在完全不产生真实输入（以前会真的发几个松手事件）。

### 验证 / Verified

Debug 与 Release × x64 / x86 全量构建零告警（含 `/analyze`）；2621 条断言通过；
`e2e` 与 `diagnose` 冒烟各 0 failure。

---

## 2.1.3 — 2026-11-25

### 修复 / Fixed

- **卡死（重要）** —— `SendInput` 原来是在低级鼠标钩子的回调里被调用的。低级钩子跑在
  安装它的那个线程上，而注入的事件又要再过一遍钩子链，链头正是这个线程自己 —— 自等待，
  永不返回。表现是：**全系统鼠标卡滞两三秒**（`LowLevelHooksTimeout` 到期摘掉钩子），
  之后**只有这个程序点不动**，进程结束不掉，只能注销或重启。触发条件是"松手被推迟时
  又来了一次按下"，在绘图、设计类软件里是很常见的操作。
  现在钩子回调只改状态，注入交给一直存在的推迟松手定时器（同线程，但在回调之外）。
  Injection no longer happens inside the low-level hook callback, which deadlocked
  the calling thread against itself and could only be cleared by signing out.

### 新增 / Added

- **卡死报告** —— 以前卡死什么都不留（走不到崩溃处理器）。现在有看门狗线程盯着窗口
  心跳，安静超过 10 秒就自动生成 `MouseMend-hang-<时间>.zip`（minidump + 文字报告），
  下次启动用托盘气泡告知路径。**它救不了卡死的进程，只是让下次有证据。**
  A watcher thread now writes a hang bundle, so a frozen process leaves evidence
  behind for the first time.

### 变更 / Changed

- 自检提示里的"发给客服"改为"发给作者"（英文 `support` → `the author`）。
- 手动导出的诊断包改名为 `MouseMend-diagnostics-<时间>.zip`（原 `MouseMend-support-`）。

### 验证 / Verified

Debug 与 Release × x64 / x86 全量构建零告警（含 `/analyze`）；2594 条断言通过；
`e2e` 与 `diagnose` 冒烟各 0 failure；看门狗经"只挂起 UI 线程"实测，15 秒内产出报告。

---

## 2.1.2 — 2026-11-23

> 2.1.0 与 2.1.1 是内部阶段版本，没有发布；2.1.2 是 2.0.0 之后的第一个发布版。
> 2.1.0 and 2.1.1 were internal steps and were never published. 2.1.2 is the
> first public build after 2.0.0.

### 修复 / Fixed

- **闪退（重要）** —— 拦截证据那行把毫秒数当成字符串指针去读（格式串写了 `%s`，
  调用处传的是整数）。任何一次被拦下的点击都可能让程序直接退出，2.0.0 起存在。
  反馈中"连点几十下就崩""看到拦截数据后点刷新就崩"都是它。
  A duration was passed to a `%s` conversion, so printf read the millisecond
  count as a string pointer. Any blocked click could crash the program.
- **崩溃转储不完整** —— `dbghelp.dll` 改为从 `System32` 绝对路径加载。之前会被
  其他软件带进进程的副本顶替，实测只记录到 1 个线程。
  The minidump writer now loads dbghelp from System32 by full path; a foreign
  copy had been winning, and the dump held a single thread.
- **窗口跑到屏幕外** —— 当屏幕工作区比窗口小时（高缩放 + 小屏），主窗口居中会算出
  负坐标，标题栏被推到屏幕上方、抓不回来。改为贴左上。
  A window larger than the work area is now pinned to the top left instead of
  being centred off screen.

### 新增 / Added

- **崩溃报告包** —— 崩溃时在程序目录生成单个 `MouseMend-crash-<时间>.zip`，
  内含 minidump、最近 96 条判定、当时的全部设置和异常信息。同目录不可写时依次退到
  桌面 / `%LOCALAPPDATA%` / `%TEMP%`。下次启动会用托盘气泡提示报告在哪。
  托盘菜单「高级 → 导出诊断报告」可随时手动导出同一份报告。
  One zip per crash, containing the dump, the last 96 decisions, the settings
  and the exception. Also available on demand from the tray menu.
- **窗口标题带版本号** —— `MouseMend v2.1.2 —— 鼠标体检修复工具`，以后升版本只改
  `version.h`。
- **格式串静态检查** —— `tests/tools/audit_printf.py`，逐个调用点核对格式串与实参
  类型。上面那个闪退就是它能抓、而编译器和单元测试抓不到的类型。

### 验证 / Verified

Debug 与 Release × x64 / x86 全量构建零告警（含 `/analyze`）；2578 条断言通过
（两个架构各跑一遍）；`e2e` 与 `diagnose` 冒烟全绿。

Debug and Release on x64 and x86 build with no warnings including `/analyze`;
2578 assertions pass on both architectures; both smoke suites are green.

## 2.0.0 — 2026-11-22

首个 MouseMend 版本：更名为 MouseMend、全新的鼠标体检窗口、逐键阈值、智能拖拽、
钩子看门狗、可选的拦截历史与气泡提示。

First MouseMend release: rebrand, the check-up window, per-button thresholds,
Smart Drag, the hook watchdog, optional history and balloons.
