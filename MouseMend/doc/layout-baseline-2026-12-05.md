# 设置页布局基线

> 由 `tests/tools/layout_audit.py` 从 `MouseMend.rc` 直接解析生成，**不要手改**。
> 单位是对话框单位（DLU）。模板用点制字体 + `DS_SETFONT`，DLU 会随 DPI 缩放，
> 所以这份报告量的是"结构是否整齐"，像素级的观感要在 100/125/150% 下另看。

生成命令：`python tests/tools/layout_audit.py --out doc/layout-baseline-2026-12-05.md`


## 其他对话框（只给规模，明细见各自小节）

| 对话框 | 尺寸 | 控件数 |
|---|---|---|
| IDD_SETTINGS | 477 × 311 | 28 |
| IDD_ABOUT | 300 × 279 | 7 |
| IDD_HELP | 340 × 250 | 3 |
| IDD_SETTINGS_MAIN | 380 × 268 | 5 |

> 设置页之外的窗体不在本轮范围：体检窗口 477 × 311 是另一个话题，
> 关于窗与输入框已经单独处理过（见 doc/changes-2026-12-04.md）。


## IDD_PAGE_GENERAL（350 × 210 DLU，10 个控件）

**左边缘**：4 种

| x | 控件数 | 控件 |
|---|---|---|
| 7 | 6 | IDC_G_ENABLE、IDC_G_PAUSE_LABEL、IDC_G_LANG_LABEL、IDC_G_AUTOSTART、IDC_G_NOTIFY、IDC_G_LOG |
| 18 | 1 | IDC_G_OPEN_ON_START |
| 100 | 2 | IDC_G_PAUSE、IDC_G_LANG |
| 207 | 1 | IDC_G_OPEN_LOG |

**行**：7 行（按垂直中心聚类）

行内共心：全部以中心对齐

**行距（中心到中心）**：18.5、23、18.5、14、18、14

分布：18.5 出现 2 次、14 出现 2 次、23 出现 1 次、18 出现 1 次

**右边缘（只算按钮/下拉/编辑框等盒子类，共 8 个）**：最常见 207，5 种

不齐的 5 个：IDC_G_PAUSE(220)、IDC_G_LANG(220)、IDC_G_OPEN_ON_START(268)、IDC_G_NOTIFY(327)、IDC_G_OPEN_LOG(337)


**越界**：无

**重叠**：无


## IDD_PAGE_THRESHOLDS（350 × 210 DLU，45 个控件）

**左边缘**：9 种

| x | 控件数 | 控件 |
|---|---|---|
| 7 | 12 | IDC_T_HINT、1210、1211、1212、1213、1214、1215、1216、IDC_T_PRESET_LABEL、IDC_T_RELEASE_LABEL、IDC_T_DRAG_LABEL、IDC_T_HYBRID |
| 34 | 1 | IDC_T_PRESET_DEFAULT |
| 62 | 7 | 1230、1231、1232、1233、1234、1235、1236 |
| 70 | 2 | IDC_T_RELEASE、IDC_T_DRAG |
| 82 | 1 | IDC_T_PRESET_OFFICE |
| 130 | 1 | IDC_T_PRESET_STRICT |
| 226 | 7 | 1250、1251、1252、1253、1254、1255、1256 |
| 276 | 7 | 1270、1271、1272、1273、1274、1275、1276 |
| 296 | 7 | 1290、1291、1292、1293、1294、1295、1296 |

**行**：12 行（按垂直中心聚类）

行内共心：全部以中心对齐

**行距（中心到中心）**：14.5、15、15、15、15、15、15、15、14、20、17

分布：15 出现 7 次、14.5 出现 1 次、14 出现 1 次、20 出现 1 次、17 出现 1 次

**右边缘（只算按钮/下拉/编辑框等盒子类，共 34 个）**：最常见 59，9 种

不齐的 27 个：1230(222)、1270(292)、1290(312)、1231(222)、1271(292)、1291(312)、1232(222)、1272(292)、1292(312)、1233(222)、1273(292)、1293(312)、1234(222)、1274(292)、1294(312)、1235(222)、1275(292)、1295(312)、1236(222)、1276(292)、1296(312)、IDC_T_PRESET_DEFAULT(78)、IDC_T_PRESET_OFFICE(126)、IDC_T_PRESET_STRICT(174)、IDC_T_RELEASE(160)、IDC_T_DRAG(160)、IDC_T_HYBRID(257)


**越界**：无

**重叠**：无


## IDD_PAGE_CONTEXT（350 × 210 DLU，9 个控件）

**左边缘**：3 种

| x | 控件数 | 控件 |
|---|---|---|
| 7 | 7 | IDC_CX_HINT、IDC_CX_MODE_ALL、IDC_CX_MODE_WHITE、IDC_CX_MODE_BLACK、IDC_CX_LIST、IDC_CX_ADD_CURRENT、IDC_CX_FOREGROUND |
| 112 | 1 | IDC_CX_ADD_FILE |
| 207 | 1 | IDC_CX_REMOVE |

**行**：7 行（按垂直中心聚类）

行内共心：全部以中心对齐

**行距（中心到中心）**：18、14、14、44、46、19.5

分布：14 出现 2 次、18 出现 1 次、44 出现 1 次、46 出现 1 次、19.5 出现 1 次

**右边缘（只算按钮/下拉/编辑框等盒子类，共 7 个）**：最常见 327，5 种

不齐的 4 个：IDC_CX_LIST(343)、IDC_CX_ADD_CURRENT(107)、IDC_CX_ADD_FILE(202)、IDC_CX_REMOVE(277)


**越界**：无

**重叠**：无


## IDD_PAGE_LEARNING（350 × 210 DLU，11 个控件）

**左边缘**：4 种

| x | 控件数 | 控件 |
|---|---|---|
| 7 | 8 | IDC_L_ENABLE、IDC_L_BUTTON_LABEL、IDC_L_VALUES、IDC_L_CHART、IDC_L_CHATTER、IDC_L_CLICKS、IDC_L_SHADOW、IDC_L_ADOPT |
| 32 | 1 | IDC_L_BUTTON |
| 124 | 1 | IDC_L_SAMPLES |
| 137 | 1 | IDC_L_CLEAR |

**行**：8 行（按垂直中心聚类）

行内共心：全部以中心对齐

**行距（中心到中心）**：14、13.5、48.5、49.5、10、12、16.5

分布：14 出现 1 次、13.5 出现 1 次、48.5 出现 1 次、49.5 出现 1 次、10 出现 1 次、12 出现 1 次、16.5 出现 1 次

**右边缘（只算按钮/下拉/编辑框等盒子类，共 5 个）**：最常见 207，5 种

不齐的 4 个：IDC_L_BUTTON(118)、IDC_L_CHART(343)、IDC_L_ADOPT(133)、IDC_L_CLEAR(247)


**越界**：无

**重叠**：无


## IDD_PAGE_DIAGNOSTICS（350 × 210 DLU，7 个控件）

**左边缘**：3 种

| x | 控件数 | 控件 |
|---|---|---|
| 7 | 5 | IDC_D_STATS、IDC_D_LOG_HDR、IDC_D_LOG、IDC_D_EXPORT、IDC_D_OPEN_LOG |
| 120 | 1 | IDC_D_RESET_STATS |
| 238 | 1 | IDC_D_RESTORE |

**行**：5 行（按垂直中心聚类）

行内共心：全部以中心对齐

**行距（中心到中心）**：36.5、51.5、57、17

分布：36.5 出现 1 次、51.5 出现 1 次、57 出现 1 次、17 出现 1 次

**右边缘（只算按钮/下拉/编辑框等盒子类，共 6 个）**：最常见 343，4 种

不齐的 4 个：IDC_D_EXPORT(113)、IDC_D_RESET_STATS(228)、IDC_D_OPEN_LOG(113)、IDC_D_RESTORE(330)


**越界**：无

**重叠**：无

