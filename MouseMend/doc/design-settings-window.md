# 设置窗体设计方案（2.6.x）

> 状态：**方案定稿，未实现**
> 日期：2026-11-29
> 关联：`doc/design-v2.5.0-usability.md`（体检窗口）、`doc/publish-runbook.md`（发版）

---

## 1. 要解决什么

现在所有设置只有一条路：**托盘右键菜单**。它有三个绕不过去的局限：

1. **只能"勾选"，不能"输入"**。阈值只能从固定档里挑，没法输 47ms；白名单只能"排除当前程序"，没法管理一份列表。
2. **看不见全貌**。想确认"左键 50、右键 60、中键关掉了"要展开三层菜单。
3. **学不到东西**。自学习的建议是一个数字（`左 50→58`），用户看不到它凭什么这么说，所以只能盲信或盲不信。

设置窗体要做的是**同一份状态的第二个视图**：托盘负责"顺手改一下"，窗体负责"看清楚并精确改"。

## 2. 非目标（明确不做）

| 不做 | 原因 |
|---|---|
| 第二套读写逻辑 | 会立刻出现"托盘勾了、窗体没勾"。见 §4 |
| 按程序分池的阈值 | 仍按既定边界：**无限期延后，保留基础** |
| 主题/皮肤/深色模式 | 与"解决误触"无关，纯装饰 |
| 把 `IDD_SETTINGS`（体检窗口）改成设置窗体 | 那个窗口的职责是"看现在发生了什么"，混进来会两边都做不好 |

## 3. 现状求证（写方案前核过的代码事实）

| 事实 | 依据 |
|---|---|
| 窗体是**资源对话框**，`FONT 9, "Segoe UI"`，477×311 DLU | `MouseMend.rc:95` |
| 用 `CreateDialogParamW` 创建，**非模态** | `settings_window.c:2313` |
| 读：`AppSnapshot`（由 `BuildSnapshot` 填充） | `app_snapshot.h` |
| 写：`AppController`（400ms 防抖落盘） | `app_controller.h` |
| 托盘命令统一进 `command_classify()` → 四个 `Handle*Command` | `command_classify.c` |
| 阈值范围 1–200ms；延迟松手 0/20/50/100；拖动距离若干档 | `config.h` / `settings.c` |
| 白/黑名单：`ContextPathList` + `context_filter_add_path/remove_path` | `context_filter.h` |
| 学习：`learning_service_snapshot()` 给建议；`SignalRing` 给分布 | `learning_service.h` / `signal_ring.h` |
| 目标平台含 Win7：**没有按显示器 DPI**，靠 DLU 随系统缩放 | 2.5.1 的兼容性结论 |

### 3.1 求证时发现的两个缺口（方案必须处理）

**缺口一：有两个设置不在控制器里。**
`open_window_on_start` 目前是 `main.c` 直接改字段 + `SaveSettings()`；开机自启走 `autostart_set_enabled()`（注册表）。如果没有统一入口，窗体就会成为**第三个写入者**。

**对策**：给 `AppController` 补两个函数：
```c
void app_controller_set_open_window_on_start(AppController *c, bool enabled);
void app_controller_set_autostart(AppController *c, bool enabled);  // 内部调 autostart_set_enabled
```
失败（注册表不可写）要能把错误码带回给窗体，所以返回 `LONG`，`ERROR_SUCCESS` 为成功。

**缺口二：暂停状态读得到、写得到，但没有统一入口。**
现在托盘直接调 `context_filter_set_pause()`。窗体如果也直接调，两处行为容易分叉（比如托盘暂停后会刷新提示、窗体不会）。

**对策**：补 `app_controller_set_pause(AppController *c, uint32_t minutes)`，内部负责"设置暂停 + 通知观察者"。

## 4. 核心设计决定：一个设置，只有一处实现

**窗体不直接调 `app_controller_*`，而是把命令发给主窗口，走和托盘完全相同的处理函数。**

```
托盘菜单 ─┐
          ├─→ HandleSettingsCommand(IDM_*) ─→ AppController ─→ 注册表
设置窗体 ─┘                │
                           └─→ 观察者回调 ─→ 两个视图各自刷新
```

理由：

1. **不可能分叉**。托盘里"预设=办公"和窗体里"预设=办公"走同一个函数，不可能一边生效一边不生效。
2. **省一半代码**。窗体只负责"收集输入并投递命令"，不复制任何业务判断。
3. **可测**。`command_classify` 与 `Handle*Command` 已经有测试覆盖，窗体沿用即自动受测。

代价：窗体和主窗口之间要有一个约定 —— 见 §5.2。

**新增命令**（只存在于窗体的设置）：`IDM_SET_THRESHOLD_CUSTOM` 已存在（滑块拖动时可复用），另加
`IDM_TOGGLE_OPEN_ON_START`（已存在）、`IDM_SET_PAUSE_MINUTES`（新）。

## 5. 结构

### 5.1 窗口骨架

```
┌─ MouseMend 设置 ────────────────────────────┐
│ ┌常规┬阈值与手感┬白名单┬黑名单┬自学习┬诊断┐ │  ← SysTabControl32
│ │                                          │ │
│ │        （每页是一个 WS_CHILD 对话框）      │ │
│ │                                          │ │
│ ├──────────────────────────────────────────┤ │
│ │ [关于]                    [恢复默认][关闭] │ │
│ └──────────────────────────────────────────┘ │
└──────────────────────────────────────────────┘
```

- 尺寸：**620×430 DLU**（比体检窗口 477×311 宽一倍，因为要放列表和图表）；
- **每页一个独立对话框资源 + 一个 .c 文件**，用 `DS_CONTROL | WS_CHILD`，靠 `CreateDialogParamW` 的父窗口挂进 tab；
- 底部按钮区在宿主窗口里，不随页切换。

### 5.2 页接口（唯一的约定）

每页实现三个函数，签名固定：

```c
// 创建页内容（父窗口是 tab 的显示区），返回页窗口句柄
HWND page_xxx_create(HINSTANCE inst, HWND parent, SettingsShell *shell);

// 把最新状态填进控件（打开时、以及任何设置变更后调用）
void page_xxx_load(HWND page, const AppSnapshot *snapshot, const SettingsMirror *mirror);

// 可选：页被切走时的收尾（例如停止图表重绘）
void page_xxx_unload(HWND page);
```

`SettingsMirror` 是**只读镜像**，装 `AppSnapshot` 装不下的东西：

```c
typedef struct
{
    const AppSnapshot *snapshot;      // 引擎状态
    const LearningAdvice *advice;     // 建议值 + 样本数
    const ContextPolicy *policy;      // 白/黑名单 + 模式
    bool autostart;                   // 注册表实况（不是偏好）
    bool open_window_on_start;
    uint64_t pause_until;             // 0 = 未暂停
} SettingsMirror;
```

### 5.3 双向刷新

- 窗体里的改动 → `PostMessage(main_hwnd, WM_COMMAND, IDM_*, 0)` → 主窗口处理 → 观察者 → 窗体收到 `WM_APP_SETTINGS_CHANGED` → 重读镜像、重填控件；
- 托盘里的改动 → 同一个观察者 → 同一个 `WM_APP_SETTINGS_CHANGED`；
- **防回环**：`page_xxx_load()` 内部设置控件时用 `SendMessage(BM_SETCHECK)` 而不是模拟点击，且加一个 `loading` 标志让 `WM_COMMAND` 直接返回。

## 6. 分页与控件

### 6.1 常规（IDD_PAGE_GENERAL）

| 控件 | 类型 | 行为 |
|---|---|---|
| 启用防护 | 复选框 | `IDM_TOGGLE_ENABLE` |
| 暂停 | 下拉（不暂停 / 5 / 10 / 30 分钟 / 自定义） | `IDM_SET_PAUSE_MINUTES`；暂停中显示剩余时间 |
| 语言 | 下拉（跟随系统 / 中文 / English） | `IDM_LANG_*` |
| 开机自动启动 | 复选框 | `IDM_TOGGLE_AUTOSTART`；**禁用时下面一行变灰** |
| └ 开机时打开主窗体 | 复选框（缩进） | `IDM_TOGGLE_OPEN_ON_START`；父项未勾选时禁用 |
| 拦截时弹出提示 | 复选框 | `IDM_TOGGLE_NOTIFY` |
| 把拦截记录保存成文件 | 复选框 + 「打开文件夹」按钮 | `IDM_TOGGLE_LOG` / `IDM_OPEN_LOG_FOLDER`；未开启时按钮禁用 |

### 6.2 阈值与手感（IDD_PAGE_THRESHOLDS）

每个按键一行（左/右/中/X1/X2/滚轮/横向滚轮，共 7 行，可滚动）：

```
[✓] 左键    [———————●————————]  50 ms   [ - ] [ + ]   [默认][办公][严格]
```

| 控件 | 说明 |
|---|---|
| 启用勾选 | `IDM_TOGGLE_BASE + button` |
| 滑块 | `msctls_trackbar32`，范围 1–200，`TBS_AUTOTICKS` |
| 数字 | 只读文本（拖动时实时更新）或可编辑 edit（`ES_NUMBER`） |
| ± 按钮 | 每次 5ms，便于键盘用户 |
| 预设 | 三个按钮，作用于**全部按键**，需二次确认 |

下部：延迟松手（下拉 0/20/50/100）、拖动距离（滑块 0–20 px）、混合启发式（复选框 + 一句"什么时候该关"）。
**注意**：延迟松手 = 0 时其余两项变灰（它们只在扣松手时有意义）。

### 6.3 白名单（IDD_PAGE_WHITELIST）与 6.4 黑名单（IDD_PAGE_BLACKLIST）

两页结构相同，各自顶部放**同一组**模式单选（勾哪页都一样，联动刷新另一页）：

```
( ) 全部放行   ( ) 仅白名单生效   ( ) 仅黑名单生效   ( ) 全部拦截
─────────────────────────────────────────────
 [ 列表：程序名（短路径）        ]  [添加当前程序]
 [                               ]  [从文件添加…]
 [                               ]  [移除选中]
 当前前台：chrome.exe  （已在该列表中 / 不在）
```

| 控件 | 说明 |
|---|---|
| 模式单选 ×4 | 两页共享同一组 id，`page_load` 只勾选当前模式 |
| 列表 | `ListBox`（`LBS_NOTIFY | WS_VSCROLL`）；显示 `context_shorten_path()` 的短路径 |
| 添加当前程序 | `IDM_CONTEXT_ADD_WHITE/BLACK`；拒绝系统进程时用现有提示 |
| 从文件添加 | 新的：`GetOpenFileNameW` → `app_controller_add_context_path()` |
| 移除选中 | `app_controller_remove_context_path()` |

### 6.5 自学习（IDD_PAGE_LEARNING）

```
[✓] 启用自学习         样本：左 214 / 右 96 / 中 0
[ ] 自动采用建议（护栏：单次 ≤20%、每日 ≤3 次、影子否决、可一键回退）

   位置分布（本次会话）
   60 │                    ▏
   40 │  ██                ▏            ▂ 弹跳（上一次按下 < 12ms）
   20 │  ██  ██            ▏            ▃ 人手（上一次按下 ≥ 12ms）
    0 └────────────────────┴───────
      0        20    30   40       64  (ms)
                          ↑当前 50   ↑建议 58

   若采用 58 ms：过去这些点击里会多挡 2 次、少挡 0 次
   [采用建议]  [清空学习数据]
```

**为什么画直方图而不是曲线**：手里的数据是 264 个离散桶。曲线会暗示"桶之间的值也存在"，而实际上 40ms 和 41ms 是两个确定的桶。直方图能同时说清三件事：两类分布的形状、当前阈值在哪、建议值在哪。
真需要曲线，得先做核密度估计——那是"不知道要看什么"时才付的成本。

**绘制的三条约束**：
1. 只用 `Polyline`/`FillRect`，**不引入任何库**；
2. 双缓冲（内存 DC），避免闪烁；
3. **只在数据变化或页切换时重绘**，不挂在 200ms 的状态定时器上（那是给状态灯用的）。

### 6.6 诊断（IDD_PAGE_DIAGNOSTICS）

| 控件 | 说明 |
|---|---|
| 实时日志 | 把现有 `.log` 窗格（`render_live_log`）搬进来，带按键筛选 |
| 统计 | 拦截总数、按按键分布、钩子恢复次数、未处理菜单命令数 |
| 导出诊断包 | `IDM_EXPORT_SUPPORT` |
| 恢复默认 | `IDM_RESTORE_DEFAULTS`，**二次确认**（不可撤销） |

「关于」不进分页：左下角小按钮弹现有 `IDD_ABOUT`。

## 7. 国际化

每个新文案要在**三处**出现，否则 `lang_str()` 会拿到空串：

1. `src/ui/language.h` 的 `LangStringId` 枚举（尾部追加，勿插队）；
2. `language.c` 英文字符串表；
3. `language.c` 中文字符串表。

**这条有测试兜底**（`test_core.c:176-198`）：对每种语言遍历 `0..STR_COUNT`，断言 `lang_str()` 非空；
再逐条比对两种语言的**占位符数量和类型**一致（`test_core.c:200-212`）。
所以漏填一处 = 测试红，不是等用户看到空白。新增带 `%u`/`%s` 的文案时，两边占位符必须同序同型。

## 8. 文件布局

```
src/ui/settings_window.c        现有体检窗口（不动，只删掉「设置」按钮的占位提示）
src/ui/settings_shell.c         新：宿主窗口、tab 切换、镜像装配、命令投递、刷新
src/ui/pages/page_general.c
src/ui/pages/page_thresholds.c
src/ui/pages/page_whitelist.c
src/ui/pages/page_blacklist.c
src/ui/pages/page_learning.c
src/ui/pages/page_diagnostics.c
src/ui/pages/page_chart.c       新：直方图绘制（被 learning 页复用，也可单测）
MouseMend.rc                    新增 IDD_SETTINGS_MAIN + 6 个页对话框
```

## 9. 分三期

| 期 | 内容 | 规模 | 完成判据 |
|---|---|---|---|
| **2.6.0** | 骨架 + 常规 + 阈值与手感 + 关于入口；删掉「设置」占位 | ~1100 行 | 托盘能做的每一项，窗体里都能做，且两边同步 |
| **2.6.1** | 白名单页 + 黑名单页 + 从文件添加 | ~550 行 | 列表可增删、模式联动、前台程序高亮 |
| **2.6.2** | 自学习页 + 直方图 + 影子数字 | ~600 行 | 图上能看出"弹跳"和"人手"两团，且建议值有据 |

## 10. 测试计划

**单测（进 `test_core.c`）**
- `settings_shell_mirror_fill()`：给定快照/建议/策略，镜像字段正确；
- 图表分桶：给定 `SignalRing` 的计数，直方图采样结果正确（含 0 全空、单桶极值、256 桶上限）；
- 滑块 ↔ 数值转换：1、200、越界、步进；
- 每页 `load()` 对"全关/全开/中间态"三种输入不崩（空快照、空策略）。

**冒烟（`tests/smoke/`）**
- 打开设置窗体 → 切六个页 → 关闭 → 进程仍活着、没有新增句柄泄漏；
- 从托盘改一项 → 窗体（若开着）显示同步；
- 从窗体改一项 → 托盘菜单读回一致。

**手验（只能人做）**
- 100% / 125% / 150% 三档缩放，文字不发虚、控件不重叠；
- Win7 上打开（DLU 缩放路径与 Win10 不同）。

## 11. 风险与对策

| 风险 | 影响 | 对策 |
|---|---|---|
| 页内控件在 125% 下挤压 | 中文文案被截断 | 所有页用 DLU 布局 + `按文字宽度算最小宽`；中文串比英文长 30% |
| 双向刷新回环 | 无限重绘/卡顿 | `loading` 标志 + 只在值**真的变化**时投递命令 |
| 白/黑名单页直接改列表 | 与钩子线程竞争 | 一律走 `app_controller_*`（内部加锁 + 发布新快照） |
| 图表挂在定时器上 | 每次 200ms 重绘 264 桶，CPU 白涨 | 只有数据变化/切页才画 |
| 窗体改写设置绕过防抖 | 拖动滑块写几百次注册表 | 滑块用 `WM_HSCROLL` + 200ms 合并，落盘仍由控制器统一防抖 |
| 删掉「设置」占位后按钮无反应 | 用户以为坏了 | 2.6.0 必须一次接上；不接就不删占位 |

## 12. 实施清单（2.6.0 逐项）

1. `app_controller_set_open_window_on_start()` / `_set_autostart()` / `_set_pause()` 三个缺口补上（含单测）；
2. `MouseMend.rc`：`IDD_SETTINGS_MAIN`（tab + 底部按钮）+ `IDD_PAGE_GENERAL` / `IDD_PAGE_THRESHOLDS` / `IDD_PAGE_DIAGNOSTICS` 三个页；
3. `settings_shell.c`：创建、切页、镜像装配、命令投递、`WM_APP_SETTINGS_CHANGED` 刷新；
4. `page_general.c`：7 个控件 + 开机自启那一行的启用/禁用联动；
5. `page_thresholds.c`：7 行 × (滑块 + 数值 + ± + 预设)，延迟松手/拖动距离/混合；
6. 主窗口：`IDM_OPEN_SETTINGS` 打开新窗体；`WM_COMMAND` 收到窗体的命令后，改完广播刷新；
7. 删掉 `STR_SETTINGS_PENDING` 与「设置」按钮的占位分支；
8. 文案三处同步（enum + en + zh）；
9. 单测 + 冒烟 + 三档缩放手验。

## 13. 方案自评（写完回头挑自己的毛病）

| 发现的毛病 | 严重度 | 处理 |
|---|---|---|
| **v1 让每页直接调 `app_controller_*`** —— 会把"托盘改了、窗体没同步"的概率从 0 提到有 | 高 | 改成"页面投递 `IDM_*` 命令"，§4 重写。副作用是新增命令要进 `command_classify`（一行） |
| **v1 漏了三个不在控制器里的设置**（开机自启 / 开机开窗 / 暂停） | 高 | §3.1 补上缺口，列为实施第 1 项 |
| v1 用像素尺寸（720×520） | 中 | 改 DLU（620×430）；Win7 无按显示器 DPI，像素布局在 150% 下会挤 |
| v1 没考虑滑块拖动会写几百次注册表 | 中 | §11 补"200ms 合并 + 控制器防抖" |
| v1 把图表挂在状态定时器上 | 中 | 改成按需重绘（§6.5 三条约束） |
| v1 没写"删占位"与"接上真窗体"必须同一次提交 | 低 | §11 补 |
| v1 的白/黑名单"两页同一组单选"可能被 Win32 当作两个独立控件组 | 中 | 实施时用同一组 control id、在两页的 `WM_COMMAND` 里互换 → 由 shell 统一拦截，两页只显示 |
| v1 没写测试 | 高 | §10 补齐三层 |

**保留不动的判断**：直方图而非曲线；每页独立对话框而非单页堆控件；不设"确定/取消"（与托盘行为一致）。

**自评时又核了一遍事实**（免得文档里写着没验证的话）：

| 文档里的断言 | 核实结果 |
|---|---|
| 漏一条文案会被测试抓到 | ✅ `test_core.c:181-187` 断言非空，`:200-212` 断言占位符一致 |
| 三个设置不在控制器里 | ✅ `app_controller.h` 无 open_window / autostart / pause |
| 窗体是资源对话框、非模态 | ✅ `MouseMend.rc:95`、`settings_window.c:2313` |
| 阈值 1–200 可自由取值 | ✅ `THRESHOLD_MIN_VALUE` / `THRESHOLD_MAX_VALUE` |
| 白/黑名单走 `context_filter_*` | ✅ `context_filter.h` 有 add/remove/set_mode/copy_policy |

**未验证、留给实施时确认的两点**：
1. `WS_CHILD` 页对话框在 tab 控件下的字体继承（`DS_SETFONT` 子对话框是否吃掉父窗口字体）——需要实机看一次；
2. 620×430 DLU 在 150% 下底部按钮是否被挤出——量完再定最终尺寸。
