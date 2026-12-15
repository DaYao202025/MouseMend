# 钩子回调与窗口过程的可测化（方案，2026-12-04）

> 对象：`audit-2026-11-28` §3 第一条与 `audit-2026-12-04` §5 记录的结构性风险——
> **钩子回调与窗口过程零单测**，作者原话是「唯一一处改错了没人会发现的地方」。
> 本文是可执行的分阶段计划；实施中若与本文冲突，先改本文。

## 0. 结论先行

**不重写，只搬家。** 分五个阶段（P0–P4），每阶段单独提交、单独可回退。

- **P0 零代码改动**：`mouse_hook_get_button` 已经是公开纯函数，只是没人测它。先补测试，
  当天就能把"按键解码"这一块从零覆盖抬起来。
- P1/P2 把回调里的运算搬成纯函数。**实测：回调从 84 行降到 63 行，不是最初估计的 35 行**——
  84 行里只有约 25 行是字段赋值，其余是门禁、事件计数、移动轨迹、委托与兜底，搬不出去。
- P3 用项目自带的 trace 构建做前后对照，证明"搬家"没有改行为。
- P4 把窗口过程的命令入口表化，让"加了菜单项忘了接线"变成断言失败。

不追求把 `g_app` 抽出成参数——那是重写，不是可测化。

## 1. 现状

### 钩子回调 `src/core/mouse_hook.c:53-143`（90 行）

| 行 | 做的事 | 能测吗 |
|---|---|---|
| 53-61 | 门禁：`nCode == HC_ACTION` 且 manager 非空 | 依赖全局，不可测 |
| 59 / 140 | 回调深度计数（成对） | 副作用，不可测 |
| 63-70 | 事件计数 + 移动轨迹 | 副作用，不可测 |
| 72-79 | 跳过移动消息；按钮解码 + 范围校验 | **解码可测**（已是公开函数） |
| 83-111 | 时间戳、注入标记、间隔计算（含饱和） | **可测，需搬出** |
| 113-123 | 滚轮增量、按下状态、坐标 | **增量可测，需搬出** |
| 125-136 | 委托 manager->callback，未处理则 CallNextHookEx | 不可测 |

### 窗口过程 `main.c:2644-2968`（324 行，23 个 case）

分支构成：`WM_APP_STATE_CHANGED`、托盘通知、两条带值消息、`WM_COMMAND`（按
`command_classify` 分四组）、定时器、`WM_CLOSE` / `WM_DESTROY`。

其中**命令分类已经抽过一层**（`src/core/command_classify.{c,h}`，有 `command classify` 测试组），
所以剩下的不是"一坨"，而是"四个处理函数 + 一层分发"。缺少的是**入口完整性**与
**消息到动作的映射**这两块。

## 2. 判据

一条标准：**能不能在没有消息循环、没有真实输入的情况下，用合成数据断言输出。**

按这条切：

- 能测：消息 → 事件的翻译、参数校验、映射表、分类。
- 不能测：谁调用它、什么时候调用、调完之后窗口长什么样。

后者靠 e2e 与人工确认；把前者抽干净，才谈得上"改错了有人会发现"。

## 3. 钩子回调：四个阶段

### P0 · 补测已有的纯函数（零代码改动）

| 函数 | 位置 | 说明 |
|---|---|---|
| `mouse_hook_get_button(WPARAM, PMSLLHOOKSTRUCT)` | `mouse_hook.c:209-225` | 只读 `wParam` 与 `pdata->mouseData`，无全局 |
| `mouse_hook_is_button_down(WPARAM)` | `mouse_hook.c:228-239` | 只做消息分类，无全局 |

用例（`hook button decode` 组，约 10 条）：

- 左/右/中键的 down 与 up 各一条
- `WM_XBUTTONDOWN` + `XBUTTON1` → X1；`WM_XBUTTONUP` + `XBUTTON2` → X2
- `WM_MOUSEWHEEL` → WHEEL；`WM_MOUSEHWHEEL` → HWHEEL
- `WM_MOUSEMOVE` → UNKNOWN

**顺带记录一个事实**：`mouse_hook_get_button` 在 XBUTTON 分支直接解引用 `pdata`，
传 NULL 会崩。当前唯一调用点保证非空，所以不构成缺陷；测试里不要传 NULL，
但这一条值得写进注释，免得将来有人拿它当通用函数用。

### P1 · 抽出间隔计算与滚轮增量

```c
// 间隔：毫秒级时间戳拿不到这个精度，所以回调里用 QPC 单独量
uint32_t mouse_hook_gap_us(uint64_t now_us, uint64_t previous_us);   // 0 表示没量到
int32_t  mouse_hook_wheel_delta(UINT msg, WORD mouse_data);          // 竖向与横向同规则
```

用例（`hook gap` 组）：

| 输入 | 期望 |
|---|---|
| `previous == 0`（本会话第一次） | 0 |
| `now == previous` | 0 |
| `now < previous`（时钟回调） | 0，且不产生负值 |
| `now - previous == 1` | 1 |
| `now - previous == UINT32_MAX + 5` | `UINT32_MAX`（饱和，不截断成小数） |

滚轮组覆盖 `+120 / −120 / 0`，以及横向滚轮同样的符号规则。

### P2 · 抽出事件装配

```c
// 返回 false 表示这条消息不该派发（移动消息、按钮越界）
bool mouse_hook_build_event(UINT msg, PMSLLHOOKSTRUCT data,
                            uint64_t now_tick, uint64_t now_us,
                            uint64_t *last_us_slot, MouseEvent *out);
```

回调体随后缩成：门禁 → 计数 → 移动轨迹 → `build_event` → 委托 → 兜底 → 深度递减。

用例（`hook event build` 组）：

| 场景 | 期望 |
|---|---|
| `WM_MOUSEMOVE` | false（不派发） |
| 左键按下 | `button=LEFT, is_down=true` |
| 左键松开 | `button=LEFT, is_down=false` |
| `LLMHF_INJECTED` | `is_injected=true`，且 `last_us_slot` **未被更新** |
| `LLMHF_LOWER_IL_INJECTED` | 同上（提权窗口注入） |
| 竖向滚轮 +120 | `data=120` |
| 非法 `wParam` | false |

注入那条是重点：它是 Smart Drag 不误判的根，改了没人发现的话，宏与远程桌面会开始丢点击。

### P3 · trace 前后对照（证明"只搬家"）

项目已有 `MouseMendTrace` 工程（`MOUSEMEND_TRACE` 四个配置全开，日志写到 `%TEMP%\MouseMend-trace\`，
需 `--trace` 开关；`build-test.bat trace` 只编这一支）。

**但实测后要修正原先的设想**：trace 不能当这一阶段的主证据，原因有两条，都在代码里。

1. `SendInput` 造的输入一定带注入标记，而 `mouse_hook_build_event` 对注入事件**直接跳过间隔**
   （`is_injected` 时 `gap_us` 恒 0）。也就是说，脚本化的合成输入恰好绕开 P2 要搬的那段运算。
2. 真实手感无法复现：两次运行之间，人手产生的间隔不可能一致，前后对照没有可比性。

**因此把证据分工改成：**

| 证据 | 覆盖什么 | 不覆盖什么 |
|---|---|---|
| `hook event build` 单测（18 条） | 七个字段逐个断言，含间隔、注入、滚轮、坐标 | 钩子是否真装上了 |
| trace 前后对照 | 启动序列、`hook-install` 是否仍成功、进程是否成活 | 任何间隔计算 |

实测记录（2026-12-04）：改前基线 `L 27 app-start` / `L 8539 hook-install`；改后
`L 25 app-start` / `L 8285 hook-install`——序列一致，时间差为调度噪声。

这条修正本身就是"第 5 步评估并修订方案"的产物：**先按设想写方案，实测后发现证据强度不够，
就把证据分工改掉并写清理由**，而不是拿一份证明不了什么的 trace 去宣称"行为未变"。

## 4. 窗口过程：两个阶段

### P3b · 托盘通知 → 动作

```c
typedef enum { TRAY_ACTION_NONE, TRAY_ACTION_SHOW, TRAY_ACTION_MENU } TrayAction;
TrayAction tray_message_action(UINT msg);
```

左键抬起 → 显示，右键抬起 → 菜单，双击 → 显示，其余 → 无。
用例 `tray message action`（4-6 条）。这块现在埋在 `WM_NOTIFYICON` 的 `if` 里，
抽出来顺带让"双击和单击行为不同"这件事有据可查。

### P4 · 命令入口表

现状：加一个菜单项要动四处（`menu_ids.h` 定义、托盘菜单构建、`command_classify` 分组、
四组处理函数之一）。漏最后一处，症状是"菜单项点了没反应"，且没有任何测试会发现。

```c
typedef struct {
    UINT id;
    void (*apply)(void);
    bool needs_save;      // 是否需要落盘
    bool needs_tooltip;   // 是否需要刷新托盘提示
} CommandEntry;
```

两个断言：

1. `menu_ids.h` 里每个 `IDM_*` 在表里**恰好出现一次**（不能漏、不能重）。
2. 表里每一项的 `id` 都能被 `command_classify` 归到非 `COMMAND_GROUP_NONE` 的组。

这样"漏接线"从运行期症状变成断言失败。

**边界**：表驱动只覆盖 `WM_COMMAND` 的四个组；`WM_APP_*` 的带值消息不并入
（它们的参数形状不同，硬并会让表变成联合体）。

## 5. 明确不做

| 不做 | 理由 |
|---|---|
| 把 `g_app` 拆成参数传进 WndProc | 波及 `main.c` 两百多处引用与全部测试文件，属重写；收益是"能测更多"，但风险是"整段最危险的代码重排一遍" |
| 引入测试框架 | 现有 `test_common.h` 的 `CHECK` 够用，换框架等于把 4289 条断言重写一遍 |
| 改钩子回调的判定顺序 | P1/P2 只搬运算，不合并条件。任何"顺手优化"都单独一轮 |
| 给 `WM_CLOSE` / `WM_DESTROY` 写单测 | 窗口生命周期依赖真实窗口，属于 e2e 的领域，硬测只能测到 mock，价值低 |

## 6. 验收（每阶段都要过）

| 阶段 | 判据 |
|---|---|
| P0 | 新增 `hook button decode` ≥10 条；**不改产品代码**，单测差额 = 新增条数 |
| P1 | 新增 `hook gap` ≥8 条 + `hook wheel delta` ≥6 条 |
| P2 | 新增 `hook event build` ≥12 条（实测 18 条）；回调行数 84 → 63（估算 35 是错的，原因见 §0） |
| P3 | trace 对照一致；`e2e` / `stuck_key` 各 0 failure（`SKIP` 不算通过） |
| P4 | 新增 `command table`（每个 `IDM_*` 一条）；加一个假 ID 必须让断言变红 |

所有阶段共同：构建 + 双平台单测 + `audit_printf`，**单测差额必须能逐条算清**。

## 7. 顺序与回退

**P0 → P1 → P2 → P3(trace 对照 + 托盘映射) → P4。**

- 每阶段一个提交，信息写"为什么这一步安全"。
- P2 涉及热路径：若 trace 对照不一致，回退 P2 即回到已验证的 P1 状态。
- P4 改动面最大（命令表），但它是纯结构性的、不碰钩子，可与前面任何阶段解耦。
