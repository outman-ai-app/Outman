# Windows Alpha 进度

## 2026-12-27 · 预算页刷新与修复版发布审计

- 修复任务设置入口直达预算分类时清除了旧用量，却没有触发新查询的问题。现在进入预算分类会读取当前任务账本，费用与预算百分比正确显示。
- 修正全量 UI 测试对设置页主题卡片的定位顺序，先滚动到控件可视区域再核对，没有删除控件断言。
- 修复版候选包 `dist/final-review-fix1/outman-windows-x64.zip` 完整发布审计、审批 120 秒超时和工作区 UI 回归通过。SHA-256 见[审计记录](AUDIT.md)。
- 页面清单仍为 100%。T01–T22 为 **21 项通过、1 项部分通过、0 项未验证**。T17 仅剩跨屏实机验证，需第二块显示器。

## 2026-12-26 · 长命令审批与讲述人

- 双栏和 480×420 长命令审批、Windows 讲述人审批焦点与 175% 缩放五分钟回归通过。Claude Code 本地回环 5/5 通过。详见[审计记录](AUDIT.md)。
- 前端页面清单 100%。T01–T22 共 **20 通过、2 部分通过、0 未验证**。T18 沿用原候选包证据。

## 2026-12-27 · 多 Agent 服务商和 Claude Code 实测

- 服务商配置现可声明 Anthropic 和 Responses 两种接口。任务按所选 CLI 调用对应接口，同一渠道可供 Claude Code 与 Codex 使用。旧单协议配置继续有效。客户端 Debug 已构建，渠道页回归通过，后端及 Claude CLI 本机回环测试 20/20。
- 使用用户已保存的 CodeProxy 凭据和 `claude-sonnet-4-6`，在隔离临时项目完成两轮真实 Claude Code 项目任务。首轮通过 Write 审批新增标记文件并核对 Diff，第二轮沿用同一 CLI session 通过 Read 读回文件。两轮用量已记录，服务未提供可确认费用，金额未知。测试用期生成记录已核对。
- 前端页面清单 100%。T01–T22 共 **21 通过、1 部分通过、0 未验证**。T06 更新为通过。T17 五档单屏缩放与五分钟驻留通过；当前只有一块活动屏幕，跨屏项保留。
- 当前 Debug 版双栏与 ConPTY 回归通过，终端中文输入、39×20 调整至 39×14、Ctrl+C、双任务隔离、切换 Shell 和多行命令确认均通过。完整记录见[审计记录](AUDIT.md)。

## 2026-12-27 · T17 单屏 DPI 实机验证

- 当前 `apps/windows/x64/Debug/outman.exe` 在 100%（96 DPI）、125%（120 DPI）、150%（144 DPI）、175%（168 DPI）和 200%（192 DPI）下，均通过宽窗、窄窗、最大化与还原、导航焦点及草稿保留检查。200% 下测试窗口高度按屏幕工作区限制为 660。
- 每档开始前用 Windows API 核对实际系统 DPI，结束后恢复原来的 175% 并再次回归。没有改分辨率。当前单屏，跨屏验证保留未测，因此 T17 仍为部分通过。
- 前端页面清单 100%。T01–T22 共 **21 通过、1 部分通过、0 未验证**。

## 2026-12-26 · 双栏发送失败与断线恢复

- 双栏中的发送请求失败后，错误提示跟随发出请求的会话，原草稿可继续编辑和重发。用本机隔离服务延迟返回任务版本冲突，旧版在另一栏弹出错误横幅，新版切回原会话时在输入框下方显示错误。
- 实时连接断开再恢复后，双栏中的原草稿、发送提示和待审批项仍在。确认沿用同一本机服务进程，副栏审批可以处理，主栏返工留下预期的两份检查证据。
- 用户确认上一轮通知设置使用正常。本轮通知、双栏草稿、并行操作及运行回归通过。开发机 175% 缩放、键盘审批和托盘回归通过。Windows 前端页面清单为 100%，T01–T22 为 **19 通过、3 部分通过、0 未验证**。

## 2026-12-26 · 通知设置保存与设置页回归

- 设置页曾用文本控件接口更新「发送测试通知」按钮，导致绘制中断、出现错误横幅，并一直阻止通知开关保存。按钮现通过自身接口更新。五个开关在启动时读取本机偏好，每次切换立即保存。写入失败会恢复原值并提示用户，日志记录错误阶段和代码。
- 旧版 `General` 自动复现设置页错误横幅，新版 `NotificationFix` 通过通知专项。鼠标开启预算提醒后，当场核对配置文件。切换分类和退出重启后仍开启，关闭再重启后仍关闭。其余四个开关也核对了写入和重启。进入设置页没有出现错误横幅或测试提醒，点击按钮后才显示测试提醒。
- 修复设置搜索结果列表的类型问题。通用设置和主题专项均通过。Windows 前端页面清单为 100%，T01–T22 为 **19 通过、3 部分通过、0 未验证**。T18 沿用原候选包证据。

## 2026-12-26 · 主题样式与通知偏好修复

- 主题切换保留了不在 `ActualThemeChanged` 中同步重建页面的崩溃修复，并在后续 Dispatcher 阶段刷新导航与设置侧栏的直接颜色绑定。最新 Release 手动切换深色、浅色后，左侧主导航、设置分类和正文颜色均可读，未出现卡死或闪退。
- 通知开关的保存事件细节已在上方最新记录更新。此前的自动化 TogglePattern 不作为真实鼠标点击证据。
- `-ThemeOnly` 通过，`-NotificationOnly` 通过，Release 原生编译通过。未调用模型，未提交或推送。
- 页面清单保持 100%；T01–T22 仍为 **19 通过、3 部分通过、0 未验证**。T18 干净 Windows 11 验收仍因环境限制未完成。

## 2026-12-26 · 主题切换崩溃修复

- 修复从深色切到浅色时偶发卡死或闪退。Windows 应用错误报告对应 `outman.exe` 在 `Microsoft.UI.Xaml.dll` / `CoreMessagingXP.dll` 中以 `0xc000027b` 退出，根因是 `ActualThemeChanged` 回调里再次同步重绘页面。现在让 WinUI 完成主题资源切换，只延迟更新标题栏图标，不在主题事务中重建页面。
- 新增 `-ThemeOnly` 隔离 UI 回归，连续切换深色、浅色、跟随系统并离开设置页，Release 版本通过，无挂起或崩溃。通知专项仍通过。
- 本轮未改变页面清单和验收状态。当前前端页面清单 100%；T01–T22 仍为 **19 通过、3 部分通过、0 未验证**。

## 2026-12-26 · 设置通用与通知

- 「通用」补齐显示语言、开机自启动、上次会话恢复、更新后准备续聊、窗口置顶、关闭策略及退出确认。续聊只准备草稿，仍由用户确认发送。新增 Ctrl+F 设置搜索和通知设置入口。
- 「通知」提供审批、完成、错误和预算提醒开关、提示音选项、通知隐私说明、测试提醒与应用内横幅。后台时调用 Windows 通知区域提示。设置保存在本机窗口偏好文件，不需要模型调用。
- Release 原生编译通过。通知专项检查六个设置分类无重叠、隔离偏好读取及重启保留、测试横幅和手动关闭。窗口气泡调用 Windows 通知区域接口，并配置为显示 Outman 品牌图标。当前桌面截图只捕获到应用内横幅，系统气泡实际显示尚未验证。
- 通用页复合自动化尚未通过。最近任务列表超时原因已定位为任务夹具在详情视图下不展示该列表，修正为直接从隔离最近任务选择后，后续双栏恢复场景仍遇到自动化焦点和窗口布局异常。不得记为通用页完整验收通过。通知页最初因 XAML 父容器嵌套而不可见，现已修复。页面清单保持 100%；T01–T22 仍为 **19 通过、3 部分通过、0 未验证**。

## 2026-12-26 · M4 逐笔对账

- 新增[本机对账接口](../contracts/v1/README.md#本地逐笔对账)。只匹配可核对的 Responses 请求，保留原估算和发生时间，实付替换有效金额后重新检查预算。用量明细按需显示差额，会话中继续隐藏逐句费用。
- 服务端 82/82，契约与类型检查通过。合成账单验证 30,000 → 27,000 微美元、重复与冲突、迟到超限及重启恢复。没有自动接入供应商后台，不能追溯缺少请求标识的旧记录。
- 原定 Windows 前端页面清单 100%。T01–T22 继续为 **19 通过、3 部分通过、0 未验证**。T18 沿用原候选包证据，未更新发布包。

## 2026-12-26 · 双栏草稿与小窗口

- 副栏显示下轮渠道和模型、草稿状态。两个任务独立提交，模型列表迟到不会替换另一任务的选项。新任务的设置按项目区分。
- [最小窗口](screenshots/layout-pane-minimum.png)中长文字在输入框内滚动，保留对话、发送目标和切换入口。恢复宽高后自动并排。原定页面清单 100%，验收维持 19 通过、3 部分通过。

## 2026-12-26 · 续聊、审批和最近任务

- 已有会话和已通过验收的项目可在空闲时选择兼容渠道、编辑模型。新设置随下一次发送入队，修复沿用已提交的设置。历史消息与用量按运行保存。跨渠道先确认共享范围，原项目工作目录不变。
- 官方 CodeProxy 与用户导入的 Smoke 分开保存。仅有 Smoke 时另列「配置 CodeProxy…」，保存后显示两条渠道。旧渠道不凭地址自动归入官方。
- 最近任务按任务标识复用控件。主副栏与确认弹窗先展示操作用途和影响，原命令折叠。验收意见选填，空白不再显示占位文字，退回后手动修复才发送反馈。
- 用户实际并行运行的两项 Codex 运费任务已人工通过。另行只读核验修改范围、测试和文档示例，详见 [审计记录](AUDIT.md)。本轮独立开发版在 `apps/windows/x64/InteractionFix`，未改发布 ZIP，未新增付费调用。
- Windows 原定前端页面清单 100%。T01–T22 保持 **19 通过、3 部分通过、0 未验证**。T06、T17、T20 仍部分通过，T18 沿用原候选包证据。

## 2026-12-25 · 用量按需查询与刷新

- [用量首页](screenshots/layout-usage-overview.png)默认只查询汇总，图表下方的[查看用量记录](screenshots/layout-usage-activity.png)按需加载，每次最多 40 条。收起或离开页面释放明细，再次进入保持收起。导出按当前筛选条件读取全部匹配记录。
- 统计卡右上角增加刷新按钮与上次更新时间。两种来源都在停留时每分钟更新，离开页面停止计时。刷新保留筛选条件和明细的收起状态。套餐额度仍需手动查询。
- 相关服务端测试 22/22，随附服务用量专项 6/6，原生测试和三组 Windows 自动化通过。详见[审计](AUDIT.md)。本轮独立开发版在 `apps/windows/x64/UsageLazy`，未改正在运行的 Release 或发布 ZIP。
- 原定 Windows 前端页面清单 100%。T01–T22 保持 **19 通过、3 部分通过、0 未验证**。T06、T17、T20 的剩余验证未变。

## 2026-12-25 · 用量总览与本机日志合并

- Windows [用量总览](screenshots/layout-usage-overview.png)新增两种来源。默认仅 Outman，选择「日志 + Outman」可合并本机 Codex 和 Claude Code 日志，记住选择。账本已有用量的会话优先使用账本，外部记录不参与预算和自动返工。对话逐条消耗已移除，预算提醒保留。
- 支持今天、7 / 30 / 90 天、1 年、全部和自定义日期。按模型、项目、智能体或 [Token 类型](screenshots/layout-usage-types.png)查看明细。趋势、[近一年活动及小时分布](screenshots/layout-usage-activity.png)、分页和 CSV 使用本机数据。统计单位为用量记录。演示模式不读取外部日志，截图来自隔离样例。
- **费用待开发**。补充模型和渠道价格版本、外部历史费用估算、缓存节省金额、服务商账单核对及套餐额度同步。当前只合计有依据的金额，未知不作零元。套餐额度为手动查询快照。其他 Agent 的日志兼容留待相应集成阶段。
- 类型、契约、服务构建、服务端回归 80/80 及原生测试通过。前端原定页面清单 100%。T01–T22 仍为 **19 通过、3 部分通过、0 未验证**。补充 T09–T12 使用记录与预算隔离证据。T06 真实 Claude 模型、T17 跨屏及长时间、T20 讲述人仍待验证。未重测独立系统，未更新 ZIP。

## 2026-12-25 · M5 检查证据、人工豁免与返工停止

- 未配置、只读跳过、取消、中断、执行失败分别显示。无 Agent 运行记录的独立检查可以直接停止。中断后保留已完成命令的证据，不重放后续命令。报告记录命令起止时间，Markdown 保留退出码、超时设置、证据位置和未执行原因。
- [人工豁免](screenshots/layout-waiver.png)逐项选择，本批共用一个必填理由。失败或跳过的检查仍保留原始状态。人工核验和豁免互斥，过期、已取消或中断的报告不能豁免，重新检查不会继承上次选择。
- 权限拒绝、没有原 Agent 运行、相同快照再次失败等情况下停止自动返工，并记录原因。开发机全量服务回归 74/74，随后新增两项返工实测 2/2，八组 Windows UI 自动化通过。[测试范围及证据](AUDIT.md)。
- Windows 原定页面清单 100%。T01–T22 保持 **19 通过、3 部分通过、0 未验证**，补充 T13–T16 证据。T06、T17、T20 仍部分通过。未使用虚拟机或收费模型，未更新发布包。

## 2026-12-25 · M3 / M4 跨项目收件箱

- [收件箱](screenshots/layout-inbox.png)与总览分开，汇总进行中、等我处理、待验收和今日费用。审批、需复查、预算、异常与中断可分别筛选。同一任务只计一次，草稿不占待办。点今日费用进入当天全项目用量。
- 打开任务时核对任务版本。审批定位原请求，检查失败展示命令、退出码和关键日志，准备失败也会展开命令输出。查看修复入口只定位，用户点击修复才会启动原 Agent。人工退回保留有效预算提醒，改时限不再清空金额提醒，任务页与收件箱共用当前周期及上限。
- 已用两个本机临时 Git 仓库实测三项待办的分类、跨项目定位、失败日志和验收后移出。演示验证审批、返工、预算调整和深色窄屏，详见[审计记录](AUDIT.md)。Windows 原定页面清单 100%。T01–T22 保持 **19 通过、3 部分通过、0 未验证**。T06、T17、T20 仍部分通过，T18 证据只对应原候选包。未使用虚拟机或收费模型。

## 2026-12-25 · M3 项目准备命令

- 项目可设置最多 8 步命令，保存和执行分别确认。新建可写任务可以准备后启动、跳过准备或取消。已有任务可单独准备、停止和重新执行。失败、超时和中断均阻止后续步骤，运行中的日志可展开查看。手动准备使旧验收结果过期。
- 修复保存准备命令重置当前检查勾选、连续输出最后一行延迟到进程退出才显示的问题。任务列表和筛选器反映准备阶段。验证真实 npm 离线安装、双任务日志隔离、停止、强制中断及重启不重放。真实 CLI 只使用本机测试端点。
- Windows 原定页面清单 100%，T01–T22 保持 **19 通过、3 部分通过、0 未验证**。本轮补充 T02、T07、T13、T16 的开发机证据。未重新验证 T18，未使用虚拟机或收费模型。

## 2026-12-25 · M3 / M6 项目任务归档与工作目录

- 新增“打开工作目录”。归档保留文件，归档后另行选择“清理工作目录…”。预检展示分支和路径，发现占用、改动、未合并或身份异常时保留目录。确认时再次核验，成功后保留分支、对话和历史报告。
- 历史验收结果保持原样。只读任务不再出现在收件箱，恢复历史后进入已完成列表。修复终端请求与清理交错时可能误打开目录的问题。Git 删除与 SQLite 写入之间中断，仅在两个对应目录均已不存在时补记结果。
- 开发机服务回归 63/63，包含 4 项清理专项。Release 原生测试、资源管理器与清理、双任务、验收时间线和工作区回归均通过，详见[审计记录](AUDIT.md)。前端原定页面清单 100%。T01–T22 保持 **19 通过、3 部分通过、0 未验证**。此次补充 T02、T16 证据，未重新验收 T18。

## 2026-12-25 · 验收时间线和快捷键提示

按用户截图修复深色下验收记录白底浅字、全窗口误弹停止快捷键的问题。右栏用时间线区分人工通过、退回、等待验收、检查结果和过期状态。需求标题保留回复定位。长需求和意见按实际排版显示两行预览，全文窗口支持滚动和复制。文件及日志仍默认折叠，人工条件超过两条时显示核验进度。对话中的检查摘要跟随主题。

构建时原程序正在运行，使用独立的 ReviewRelease 目录测试。原程序退出后核对旧版文件哈希，将已验证的程序和 XAML 同步到 `apps/windows/x64/Release`。没有关闭用户进程，未更新 ZIP。原定页面清单 100%，T01–T22 保持 **19 通过、3 部分通过、0 未验证**。本轮为 T14、T17 和 T20 补充开发机证据。未调用收费模型，未使用虚拟机。后续继续 Git 工作树管理。

## 2026-12-25 · 优先补齐 V3 正文的 P0 功能

原定 Windows 页面清单 100%。T01–T22 保留 **19 通过、3 部分通过、0 未验证**，未通过项仍为 T06、T17、T20。此表记录验收用例，不等于 V3 正文全部实现。当前开发版位于 `apps/windows/x64/Release`，此前的 p0-parallel ZIP 未包含本轮改动。

| V3 范围 | 本轮实质改动 | 尚需跟进 |
| --- | --- | --- |
| M3、M5 项目与任务 | 项目配置准备步骤和自定义检查，分开保存和执行。支持人工条件逐条核验，重验失效和 Markdown 导出 | 已补充未执行、中断和豁免，后续随双栏回归核对任务切换时的报告归属 |
| M3、M4 调度与费用 | 可调并发上限，返工次数按任务设置。共享项目日预算、账户月预算接入桌面。任务列表与看板按项目、Agent、状态筛选。用量按六项条件组合筛选，同步图表与 CSV | 跨项目收件箱及本机对账入口已补齐，真实供应商账单未接入 |
| M3、M6 工作区 | 双栏各自保留输入。任务可切换 cmd 和 Windows PowerShell，支持 ANSI 彩色输出、多行粘贴预览及执行确认。归档后可单独核验并清理 Git 工作目录 | 双栏独立交互逐条核对、独立剪贴板粘贴实测 |
| M6 交付 | 本轮仅测试开发版 | 暂缓最终发布审计，原有独立环境证据仅对应当时包。按用户要求不使用虚拟机 |

## 2026-12-25 · T17 标题栏、T20 键盘审批

p0-parallel 候选包在开发机实测 168 DPI。标题栏拖动、最大化还原、宽窄布局与草稿保留通过。键盘打开工具审批时默认聚焦取消，Enter 返回原按钮，Tab 切到拒绝，拒绝后工作树无变化。这里只验证 UI Automation 和键盘操作，讲述人结果另列。

10 分钟空闲采样 21 次通过，未覆盖持续负载。按用户要求停止使用虚拟机，后续测试限开发机隔离目录。没有修改系统缩放或启用全局讲述人。前端原定清单 100%，T01–T22 共 **19 通过、3 部分通过、0 未验证**。

## 2026-12-25 · T20 通知区点击

开发机 Windows 11 的资源管理器隐藏图标区通过两次自动化鼠标操作回归，原托盘回调专项复测通过。待审批时关闭窗口、左键恢复、右键打开菜单、取消退出、确认退出、重启核对任务和工作树均通过。未验证讲述人。前端原定清单 100%，T01–T22 仍为 **19 通过、3 部分通过、0 未验证**。

## 2026-12-25 · T18 独立环境通过

前端原定清单 100%。T01–T22 共 **19 通过、3 部分通过、0 未验证**。T06、T17、T20 尚部分通过。未调用收费模型。

Windows 11 x64 企业评估版在 VirtualBox 内断网分段验证。普通账户从资源管理器双击解压版通过，缺 Git 和 CLI 提示、私有 WinUI 与 Node、回环 401、SQLite、临时凭据、ConPTY、进程回收通过。随后安装 Git，以候选包内服务端 API 验证建任务、工作树、重启恢复、旧库迁移及双项目，3/3 通过。修复工具对 Windows 临时目录短路径的误判。保留干净系统、首次运行和 Git 三个关机快照。评估许可已过期，系统会定时关机，不能用来证明长时间稳定性。详见[审计记录](AUDIT.md)。

## 2026-12-25 · p0-parallel 候选验收

Windows 前端原定页面及交互清单 100%。按 V3 第 11 节逐项核对，**18 通过、3 部分通过、1 未验证**。T07、T12、T15、T22 本轮通过。T06、T17、T20 部分通过，T18 未验证。没有使用新的收费授权。

- 双栏切换保留主会话的历史页、折叠状态和阅读位置，参考栏独立滚动。主会话缓存上一任务，参考栏展示目标与近期输出。两套真实 CLI 通过本机模拟服务并行验证。Windows 双栏专项使用演示任务、真实 Git 工作树和 ConPTY。
- 新 ZIP 和原始 scroll-review 均通过完整审计及 120 秒审批过期。开发机 175% 缩放，未覆盖其他系统缩放、真实 IME、Narrator 或干净系统。命令、哈希、测试范围和已知限制见[审计记录](AUDIT.md)。

## 2026-12-25 · M3 / M4 / M5 并行、授权及预算

- Claude Code 2.1.358 使用本机模拟 Messages、真实文件工具和临时 Git 仓库验证拒绝写入、允许写入、Diff、重启续聊与读回。真实模型仍需单独授权。
- 双栏标题可切换任务。终端与会话草稿按任务隔离，ConPTY 随窗口调整，命令框无选区时 Ctrl+C 中断前台命令。Release 双终端专项通过。
- 项目日与账户月预算达到上限时，分别处理运行中、等待审批和排队任务。时限、无价格、预算追加、自动返工和中断后的累计用量回放通过。详见[审计记录](AUDIT.md)。

## 2026-12-25 · M6 交接包复核

- 基线 b6d2fee。原始 scroll-review ZIP 在 Windows 11 家庭版 26300 x64 开发机通过完整解压审计及 120 秒审批过期回归。逐文件比对 206/206，详见[审计记录](AUDIT.md)。
- T18 暂无独立的干净 Windows 用户环境。本机有 Node、pnpm 和本地编译工具，未检测到 Windows Sandbox、Hyper-V 管理命令或可用的虚拟机。保留未验证。

## 2026-12-25 · M2 / M3 / M5 / M6 命令滚动与按轮验收

- [连续工具操作](screenshots/layout-activity-review.png)默认折叠。摘要区分执行中、成功、失败和拒绝。展开后纵向滚动由整个会话处理。关掉换行后仍可用横向滚动条查看长行。修正历史重绘强制跳回最新消息的问题。
- [点需求标题](screenshots/layout-review-first.png)可跨页回到当轮回复。记录列出当时的文件清单、检查和人工意见。[开始验收](screenshots/layout-review-decision.png)需要明确选择通过或退回，默认取消。退回后手动发起修复才会带入意见。旧报告没有完整源码副本。
- T06 / T14 / T17 / T18 / T22 验证包括 pnpm typecheck、pnpm test:contract、pnpm test:server（45/45）、Release NativeTests、原生窗口滚轮、test-ui.ps1 的 ActivityOnly、WorkspaceOnly、ChatOnly、TrustOnly 和 test-portable.ps1。各次构建覆盖范围见[审计记录](AUDIT.md)。未请求收费模型。
- Windows Alpha 前端页面及交互清单 100%。22 项仍为 14 通过、7 部分通过、1 未验证。下一步优先在独立 Windows 11 普通用户环境验证 T18。

## 2026-12-24 · M1 / M6 项目信任确认与等待动画

- 把项目选择后的系统警告框改为 WinUI 3 [项目信任对话框](screenshots/layout-trust-project.png)。显示项目名、可复制路径、代码执行和上下文共享说明，默认选择取消。适配[窄屏英文界面](screenshots/layout-trust-narrow.png)。
- 普通对话和项目任务共用[九点等待动画](screenshots/chat-wait.gif)，显示秒数和当前状态。消息刷新时保持动画连续。关闭应用或系统动效后保留静态点阵和计时，等待审批时让位给审批卡片。
- Windows Alpha 前端页面与交互清单 100%。T01–T22 仍为 14 通过、7 部分通过、1 未验证。下一步继续 T18 干净 Windows 11 环境验证。详见[审计记录](AUDIT.md)。

## 2026-12-24 · M2 / M3 / M6 普通对话修复与历史删除

- 经单独授权，Outman 普通对话使用已保存的 CodeProxy 凭据和 gpt-6.3-astra 发送一次“你好”，收到非空回复，界面显示「已回复」。共 7,535 Token，实付金额未知。快速模式关闭，未重试。
- 修复 Responses 扩展事件误报工具调用。普通对话仍拒绝工具执行。Codex 0.171.0 目录缺少该模型时，使用新版离线目录核实的[七个思考档位和自动档](screenshots/layout-chat-effort.png)。
- 发送、续聊或手动修复时，仅允许该轮使用已绑定的凭据，取消额外弹窗。完全访问、工具权限审批保持原有规则。
- 「最近对话」每行新增「…」菜单，可[删除普通对话](screenshots/layout-chat-delete.png)，含已归档的失败记录。删除前确认，保留费用与用量，不影响 Git 项目。
- 前端页面和交互清单 100%。原生 Release、类型、契约和 42 项服务端测试通过。T01–T22 仍为 14 通过、7 部分通过、1 未验证。下一步是 T18 干净 Windows 11 环境验证。详见[审计记录](AUDIT.md)。

## 2026-12-24 · M2 / M3 / M6 无项目对话与发送快捷键

- [普通对话](screenshots/layout-chat-start.png)允许用户在未打开 Git 项目时直接提问。选择已保存的渠道和模型，使用对应的本机 CLI。普通对话仅发送文本，不创建工作树。提供解释、比较、润色三个入口。通过侧栏项目列表在普通对话和项目间切换。
- [续聊](screenshots/layout-chat-followup.png)恢复历史和最近完整问答。普通对话显示「已回复」，隐藏项目权限、终端、检查与验收。修复宽窗口会话气泡越过右边界的问题。
- T17 按用户要求统一改为 Shift+Enter 发送，单按 Enter 换行。同步中英文提示、按钮说明、辅助功能名称和[快捷键页](screenshots/layout-shortcuts.png)。Ctrl+Enter 不再发送。
- Windows Alpha 前端页面与交互清单 100%。本轮服务端 41 项测试、原生 Debug / Release、类型和契约检查通过。用本机 Codex 和回环端点验证普通对话，不消耗真实渠道额度。T01–T22 仍为 14 通过、7 部分通过、1 未验证。下一步是 T18 干净 Windows 环境验证。详见[审计记录](AUDIT.md)。

## 2026-12-24 · M2 / M3 / M4 / M6 真实 Codex 续聊、凭据与账单核对

- 新会话和续聊按完整模型 ID 匹配本机 Codex 的能力目录。gpt-6.3-astra 显示[可用的七档思考强度和自动档](screenshots/layout-run-effort.png)，[未知模型](screenshots/layout-run-unknown.png)仍能手填发送，仅使用自动档。切换模型关闭快速模式，是否提供优先服务由渠道决定。
- M2 Codex 验收通过。在 Windows 上退出并重新启动 Outman 后，仍能识别已保存凭据。先拒绝使用凭据，确认没有生成，再按授权在空仓库执行两轮真实 CodeProxy 测试。首轮新增文件并核对磁盘和 Diff，续聊从磁盘读回相同内容。
- M3 使用临时凭据独立验证跨进程保存、读取和清理。T08 新增回环服务拒绝授权、请求次数与导出检查。异常摘要只写固定阶段和错误码，测试用异常正文不进入日志。
- M4 两轮共 63,025 Token。逐轮核对服务商后台 6 笔流式请求，合计 $0.031577。响应未带可归属的实付字段，测试账本金额仍为未知。见[脱敏用量和费用明细](AUDIT.md)。
- M6 Windows Alpha 前端页面与交互清单 100%。T01–T22 共 14 通过、7 部分通过、1 未验证。下一步优先在干净 Windows 11 用户环境验收发布包，再补 Claude Code 真实冒烟。

## 2026-12-24 · M2 / M3 / M4 / M6 对话选项、失败重开与逐轮费用

- Codex 新会话和续聊支持[权限模式](screenshots/layout-run-permissions.png)、[默认和计划](screenshots/layout-run-collaboration.png)、[思考强度和快速模式](screenshots/layout-run-effort.png)。[窄窗口](screenshots/layout-run-narrow.png)保留三个入口。在输入框用 Shift+Tab 循环只读、工作区访问和自动审查，完全访问须手选并逐轮确认。计划模式只读，跳过自动检查和修复。
- [失败消息](screenshots/layout-run-recovery.png)支持[换模型并保留输入](screenshots/layout-run-retry.png)。新草稿保留渠道和本轮输入，模型留给用户选择。覆盖已有新草稿或使用变更后的渠道前先确认。不会重发、复制改动或改变原任务。
- 逐轮显示输入、输出和缓存 Token。区分估算与实付，缺失数据标为未知。运行选项与用量汇总已加入[共享契约](../contracts/v1/README.md)。本机 Codex 连接模拟 Responses 验证快速计划和普通续聊，未使用用户密钥或调用付费模型。
- Windows Alpha 前端清单 100%。T01–T22 仍为 13 通过、7 部分通过、2 未验证。下一步优先验证 Windows 凭据跨重启可用性与拒绝授权后的恢复，再核对真实服务商用量。详见[审计记录](AUDIT.md)。

## 2026-12-24 · M3 / M6 服务商卡片和导航悬停

- 修复从官方渠道重复打开空白添加页的问题。点击 CodeProxy 卡片按服务地址打开[已保存配置](screenshots/layout-provider-reopen.png)，有多个匹配项时先选择渠道。密钥字段显示固定长度圆点和凭据状态，地址变更后仍需重新填写密钥。
- 移除目录预设的额外协议勾选框。添加和保存无需先查询或指定默认模型。模型查询成功时显示数量和[可点击的模型标签](screenshots/layout-saved-credential.png)，可展开完整列表并设置默认模型。[窄窗口](screenshots/layout-saved-credential-narrow.png)自动换行。
- 已保存的渠道移到最后一组[第三方服务商](screenshots/layout-saved-providers-dark.png)，与合作伙伴使用相同的卡片布局。设置页移除重复的渠道下拉框，在新会话里切换渠道。
- [侧栏悬停](screenshots/layout-nav-hover.png)移除重复菜单名称提示，整行在 125 毫秒内放大 3.5%，离开后复原。遵循系统和应用的动效开关，保留屏幕阅读器名称。
- Windows Alpha 前端清单 100%。T01–T22 保持 13 通过、7 部分通过、2 未验证。下一步支持对话失败后保留输入、换模型重开并核对每轮用量。详见[审计记录](AUDIT.md)。

## 2026-12-24 · M3 渠道编辑、模型同步与官方渠道

- [Outman 官方渠道](screenshots/layout-providers-dark.png)独立排在合作伙伴之前。CodeProxy 默认归入官方渠道。后台支持四类目录，空分组隐藏。已在本机只读核对旧快照，远端数据库未改动。
- 在[已添加的服务商](screenshots/layout-saved-providers.png)逐条编辑。允许跳过模型查询和默认模型直接保存。[编辑页](screenshots/layout-saved-credential.png)显示凭据状态，连接配置不变时可留空沿用。历史任务保留原渠道版本。SQLite v3 升级至 v4 时自动备份，旧版无法打开新库。
- 新建会话首次展开无缓存的[模型列表](screenshots/layout-synced-models.png)自动查询，可刷新或手填。已保存渠道的查询结果可直接同步。隔离测试使用 19 个模拟模型，未发起真实模型请求。详见[审计记录](AUDIT.md)。
- Windows Alpha 前端清单 100%。T01–T22 保持 13 通过、7 部分通过、2 未验证。下一步支持会话失败后保留输入、换模型重开并核对每轮用量。

## 2026-12-24 · M3 / M4 新会话选择模型和续聊

- [新建会话](screenshots/layout-composer-channel.png)将服务商与[可编辑的模型列表](screenshots/layout-composer-models.png)分开显示。[窄窗口](screenshots/layout-composer-channel-narrow.png)将两项放在项目上方。列表按渠道合并默认模型、同地址的 Codex 默认配置、历史任务和已保存的查询结果。可手填其他模型 ID，无需复制密钥或修改渠道。这里的候选项不保证实际访问权限。
- 任务固定创建时的模型，续聊、重试、自动修复和用量沿用该选择。授权提示和回复标题会显示模型。仅收到完整消息时补显示正文，收到增量后不再重复显示。失败时根据错误码给出处理建议。
- 在正式任务流程中使用隔离的 Codex 和本机模拟服务验证两轮回复、线程恢复、用量差额及错误脱敏。修复自定义 Codex 渠道被拒绝后自动重复请求的问题。未调用真实模型。
- Windows Alpha 前端清单 100%。T01–T22 保持 13 通过、7 部分通过、2 未验证。下一步优先补充会话失败后换模型重开、保留原输入和核对用量的交互。

## 2026-12-24 · M3 在新建会话选择渠道

- 已移除设置页的“测试对话”、确认框和独立生成请求。保存渠道和选择模型不会发起对话。可选的“查询模型”仍然只读。
- 新建会话在输入框下方显示服务商和模型，渠道与设置页的选择同步。选择已保存的渠道时沿用协议对应的可用 Agent，切换渠道不清空草稿。最新布局见上方多模型截图。
- 启动后仍默认使用 CLI 认证。验证指定渠道时，在新建会话里选择对应渠道、选择可信 Git 项目并发送消息。正常会话会携带任务所需的上下文并可能产生费用。既有会话使用创建时绑定的渠道。
- 本轮前端清单 100%，T01–T22 仍为 13 通过、7 部分通过、2 未验证。下一步关注正常会话的错误提示与用量记录。未调用真实模型。

## 2026-12-24 · M3 独立测试对话（已移除）

- 在[模型服务商页面](screenshots/layout-provider-chat-test.png)选择已保存的 Responses 渠道，可点击“测试对话 · 可能计费”。弹窗显示地址和模型，默认取消。确认后只要求回复 OK，不携带项目文件、历史对话或工具。测试独立于任务，不记录到任务用量或预算，服务商可能收费。
- 测试不依赖模型列表，拒绝跨域地址和重定向，不自动重试。支持 JSON 和流式结果，未收到完整响应时不会显示通过。若连接超时，建议先核对服务商用量。
- 本地测试、类型检查、契约和服务端 32 项测试通过，详见[审计记录](AUDIT.md)。Windows Alpha 前端清单 100%，T01–T22 仍为 13 通过、7 部分通过、2 未验证。下一步核对实际渠道的对话结果。

## 2026-12-24 · M3 模型列表受限时配置 Codex

- [添加服务商](screenshots/layout-provider-editor.png)将粘贴密钥与查询模型分开。粘贴只填入表单，点击“查询模型”才读取列表和用户开启的用量信息。未发起对话时不判断生成权限。
- [列表返回 403](screenshots/layout-provider-restricted.png)、缺少接口或空列表时，仍可手填模型。选择 Codex 时可点击“使用本机 Codex 模型”，只在默认配置的服务地址及 Responses 协议匹配时填入模型名，不读取 auth.json，不覆盖已填模型。仅识别 config.toml 中简单的默认配置，独立配置档和复杂写法可手填。
- Codex 完成会话后释放通信管道，避免继承句柄的辅助进程延迟结束。使用隔离配置和本机模拟服务验证已安装的 Codex 收到流式文本，详见[审计记录](AUDIT.md)。未使用真实密钥或调用收费模型。
- 前端清单 100%，T01–T22 维持 13 通过、7 部分通过、2 未验证。下一步经授权验证真实渠道的生成、续聊与用量。

## 2026-12-24 · M3 服务商连接和 Windows 显示修复

- 应用标题、托盘、确认框、文件属性和验收报告使用 Outman，保留 outman.exe、outman:// 配置链接、用户数据和凭据标识。
- Agent 下拉框改用不透明的主题背景，已检查[深色展开状态](screenshots/layout-provider-protocol-dark.png)和[浅色展开状态](screenshots/layout-provider-protocol-light.png)。
- 内置服务启动时读取 Windows 手动代理，HTTPS 请求按此配置连接，回环地址直连。系统代理变化后需重启应用。当前未支持 PAC、代理认证及 Windows 全部绕过规则。
- 实测原版内置 Node 直连 CodeProxy 超时。独立发布版中选择无需密钥，点击测试连接后约 0.31 秒显示接口需要身份验证。未访问用户密钥或调用生成接口。网络、身份验证和本地服务错误分别提示。
- 原生测试、类型检查、接口契约、服务端 28/28 和发布版渠道专项通过。修复包位于 dist/provider-fix/，详见[审计记录](AUDIT.md)。下一步用已授权渠道检查模型列表和会话。前端清单 100%，T01–T22 仍为 13 通过、7 部分通过、2 未验证。

## 2026-12-24 · M3 服务商配置与只读查询

- [服务商目录](screenshots/layout-providers-light.png)显示实际启用数量，支持搜索、[自定义接口](screenshots/layout-provider-custom.png)及导入公开配置。[添加窗口](screenshots/layout-provider-editor.png)支持切换服务商、打开 CodeProxy 密钥管理页、粘贴、测试连接、选择模型和保存。
- [高级选项](screenshots/layout-provider-advanced.png)支持四组同源地址、认证、额外请求头、余额、币种和套餐查询。[窄窗口](screenshots/layout-provider-advanced-narrow.png)保持底部操作可见。仅 Codex Responses 和 Claude Code Anthropic 用于会话，Chat 和 Gemini 用于查询模型。
- 服务端测试 28/28、类型检查、原生与契约测试、发布版渠道专项及[解压版完整回归](AUDIT.md)通过。测试仅使用本地提供方和 Codex 初始化。下一步用授权的真实渠道验证生成、续聊、用量和第三方额度接口。T01–T22 保持 13 通过、7 部分通过、2 未验证。

## 2026-12-24 · outman 名称与图标

- [首页](screenshots/layout-home.png)、标题栏、[主题预览](screenshots/layout-narrow-Options.png)、托盘和窗口使用提供的程序图标。应用、对话框、文件属性、导出报告和发布包名称统一为 outman。旧数据目录、单实例标识和凭据前缀保持兼容。
- [浅色](screenshots/layout-providers-light.png)、[深色](screenshots/layout-providers-dark.png)和[窄屏](screenshots/layout-providers-narrow.png)服务商目录及[添加页](screenshots/layout-provider-editor.png)显示 CodeProxy 图标。修改接口地址后隐藏对应标识。图标均嵌入程序，无需联网读取。
- Debug、Release、原生测试、类型检查、契约测试、服务端 24/24、渠道、布局、托盘复测与[解压包回归](AUDIT.md)通过。本轮未调用收费模型。T01–T22 仍为 13 通过、7 部分通过、2 未验证。

## 2026-12-24 · 智能体与模型服务商设置分离

- [智能体](screenshots/layout-agents-light.png)独立显示本机程序、版本、可用状态、程序选择与 Codex 账号登录。[模型服务商](screenshots/layout-providers-dark.png)独立显示目录、添加和编辑渠道、Claude Code 渠道选择。宽屏使用侧栏，[窄屏](screenshots/layout-providers-narrow.png)使用顶部导航。
- 服务商简介位于名称下方，优势标签位于右上角。目录的 description 和 badge 可分别覆盖默认值。CodeProxy 的缺省介绍来自官网，不代表完成 GPT 或 Claude 真实模型调用。隔离测试覆盖三个分组、自定义标签、预填、编辑中来回切页、密钥清空及重启。
- 原生测试、Debug 渠道专项和 175% 缩放下的布局及键盘专项通过。首次渠道专项未读到地址校验提示，复查截图显示红色提示，后续增加了输入值检查并复测通过。独立打包至 dist/settings，解压版完整 UI 回归与[审计](AUDIT.md)通过。T01–T22 状态不变。

## 2026-12-24 · PostgreSQL 服务商目录与 CodeProxy

- 设置的模型与渠道页支持合作伙伴、常用、编程套餐三组响应式卡片。只显示已启用的非空分组。首次使用时 CodeProxy 位于常用，地址为 https://codeproxy.dev/v1。选择后先核对地址和协议，未进行模型调用。
- [数据库说明](DATABASE.md) 记录后台维护、版本冲突和本机同步。建库、建表和初始数据分别见 database/000_create_database.sql、database/001_model_providers.sql。本机 Nitro 通过 GET /api/v1/catalog 提供只读目录。后台导出启用记录后可手动刷新，数据库配置不会分发。
- 类型检查、生产服务构建、契约、原生测试、渠道交互、Release 打包和解压版完整 UI 审计通过。首次高并发服务端测试有 8 项超时，使用 node --test --test-concurrency=2 tests/*.server.test.mjs 复测 24/24 通过，未放宽断言。覆盖隔离 PostgreSQL 引擎执行、失败回滚、重复迁移、启停与排序、同步及重启。
- 远端测试库已通过 SCRAM 认证。核对已有 outman 库的归属后，新建 public.outman_model_providers 表（10 列）并写入 CodeProxy。重新连接回读确认条目已启用，分类为 common，版本为 1。同步本机后，在隔离目录用生产 Nitro 的 GET /api/v1/catalog 验证了快照来源及唯一启用条目的名称、分类和地址。
- 测试库端口不支持 TLS，本次按授权临时使用非加密连接，未修改默认加密配置。后续常规同步需启用 TLS 或使用安全隧道。未发起真实模型请求。T01–T22 仍为 13 通过、7 部分通过、2 未验证。

## 2026-12-23 · M1 本机多项目与 Git 基准

- 侧栏按项目切换最近任务，收件箱和总览仍能查看所有项目。重复打开保留同一个项目 ID。返回、前进和重开窗口可定位项目与任务。未发送的文字、检查选项和基准只在当前窗口按项目暂存。
- 设置中的分支菜单使用只读的 `GET /projects/:id/refs`。切换或刷新后只接收当前项目最新一次查询的结果。创建任务会重新核对仓库并固定基准提交。
- `pnpm typecheck`、`pnpm build:server`、`pnpm build:windows`、`pnpm test:contract`、`pnpm test:windows`、`pnpm test:server`（17/17）及 Debug `pnpm test:ui` 通过。扩充异常场景后单独复测 `pwsh -File scripts/test-ui.ps1 -ProjectsOnly` 通过。测试只用临时仓库和隔离配置，未调用收费模型。
- 下一项为 M2 的 Codex 异常事件、审批归属和续聊回放。下方前端收尾记录的 ZIP 哈希属于上一版。

## 2026-12-23 · M2 Codex 协议回放

- 保持安装版 CLI 的握手检查不启动线程。隔离回放覆盖握手、创建及续聊、UTF-8 分块、事件与用量、工具审批、取消、未知通知、失败回合、错线程审批和审批提示异常。
- 适配器现在拒绝跨线程与跨回合的增量，防止旧响应更换当前线程或回合。错线程审批明确返回拒绝，审批提示异常按拒绝处理。协议异常会结束对应的隔离子进程。
- `pnpm typecheck`、`pnpm test:contract`、`pnpm test:windows`、生产构建后的 `pnpm test:server`（18/18）和 `pnpm audit:windows` 均通过。发布审计含完整 UI Automation、隔离目录启动、私有 WinUI / Node、回环监听和未认证 401。
- 当前发布 ZIP 为 75,169,205 字节，SHA-256 为 `B02A96801053AC51451CEC5EC9C43EF3D7C8696F5527F94173337BCB9841E7A3`。此包已包含 M1 项目体验与 M2 Codex 协议修复。
- Codex CLI 0.171.0 本机 initialize 握手有既往证据。本阶段没有调用真实模型，没有验证真实文件创建、续聊用量或 Claude。

## 2026-12-23 · M3 双 Agent 隔离回归

- 扩充 T07 服务端回归，在同一生产 Nitro 实例同时运行两个独立任务，分别写入不同 Worktree。只允许文案任务的待处理审批，核对两个任务的会话事件只引用自己的运行 ID，两个目录没有对方的文件。
- 已有 T07/T08 回放同时运行 Codex 与 Claude 协议夹具，并隔离两个本机兼容端点的地址、模型和凭据。实际 Claude CLI 尚未安装，真实双 Agent 任务仍未验证。
- `pnpm build:server`、`node --test tests/m3.server.test.mjs`（3/3）、`pnpm typecheck`、`pnpm test:contract`、`pnpm test:windows`、完整 `pnpm test:server`（19/19）通过。
- M3 的模拟并行与审批隔离有测试证据。T07 完整终端交互仍部分通过，T06 的真实 Claude 和 T08 的真实供应商链路待验证。

## 2026-12-23 · M4 预算范围回归

- 新增 T12 范围测试，检查单任务限额只累计当前任务，项目日限额累计同一项目的任务，全局月限额聚合项目且跨月归零。
- `pnpm typecheck`、`pnpm test:contract`、`pnpm test:windows` 和完整 `pnpm test:server`（20/20）通过。原有回归另覆盖累计用量重放、续聊和重启水位、重复阈值提醒、迟到账单更正、软限额阻断与时限字段。
- M4 的费用金额仍是本机根据 CLI 用量和用户费率估算，供应商账单没有接入。T12 保留“中断后的迟到用量”部分限制。

## 2026-12-23 · M5 验收与返工回归

- 扩充返工准入检查，确认一次新鲜的失败快照可在次数范围内触发返工。报告过期、相同失败重放、返工次数耗尽、预算阻断或未配置检查均不自动返工。
- 已有 T13/T14 测试覆盖命令通过、失败、缺失、超时、中断、复测、未跟踪文件、过期报告、设置变化、人工确认及 Markdown 导出。
- 针对性 `node --test tests/m5.server.test.mjs` 通过。M6 全回归将覆盖全部阶段。
- T15 保持部分通过，缺少真实供应商在中断后迟到事件的独立验证。

## 2026-12-23 · M6 当前版本完整回归

- 本轮 Windows 页面和交互范围完成。项目切换、基准分支、多项目草稿隔离和 Git/CLI 错误恢复已经纳入 Debug 和发布解压版 UI Automation。前端收尾清单为 100%。
- 当前代码通过 `pnpm typecheck`、`pnpm test:contract`、`pnpm test:windows`、`pnpm test:server`（20/20）及完整 `pnpm test:ui`。当前正式包通过 `pnpm package:windows` 与 `pnpm audit:windows`，打包审计记录见 [AUDIT.md](AUDIT.md)。
- 前端清单完成度为 100%。产品整体 22 项标准为 13 项通过、7 项部分通过、2 项未验证。未通过剩余真实 CLI 与干净机器条件的标准没有算作完成。
- 下一项需分别验证真实 Codex 文件创建、续聊和用量，以及 Claude CLI 的版本、认证和真实文件变更。任务书禁止开发测试隐式消费模型额度，因此需要显式授权的模型冒烟。另一个外部验收项是在干净 Windows 11 用户环境启动 ZIP。

## 2026-12-23 · Codex 模型连接设置

- 模型与渠道页新增 Codex 连接卡片，显示 ChatGPT 账号、API Key、未登录或未知状态。状态只来自 codex login status 的安全分类，不把命令输出传给客户端。
- 新增 ChatGPT 登录和 API Key 登录入口。按钮打开 PowerShell 中的 Codex CLI 登录命令，凭据继续由 CLI 管理，工作台不会读取、显示或保存 API Key。刷新按钮重新探测状态。
- 参考 Kettu 的设置页信息卡布局，保持 Windows 原生 WinUI 3 + XAML，不引入 WebView 或跨端 UI。
- 已通过 Codex 状态分类测试、类型检查、契约测试、Windows 原生测试、完整服务端测试（21/21）、完整 UI Automation、Windows 打包和解压审计。
- 当前发布 ZIP 的 SHA-256 为 7F86FF794FD01562ED1B6A21ACF0472F676080002A21C93E1EA715FDC1999978。实际 Codex 模型仍未调用，当前机器的 CLI 状态是未登录。

## 2026-12-23 · M6 前端收尾

**本轮 Windows Alpha 前端收尾清单完成 100%。** 启动修复、键盘与布局专项、Debug 完整 UI 回归、Release 打包和解压审计均已通过。该比例只针对本轮清单，不代表 22 项跨环境验收全部通过。

本轮范围为 Windows Alpha 的页面与交互、启动修复、离线回归和本机打包。完整产品的 T01–T22 状态另见文末。可启动 [Windows x64 客户端](../dist/windows-x64/AgentWorkspace.exe)，或解压[免安装 Alpha 包](../dist/AgentWorkspace-windows-x64.zip)后启动。SHA-256 为 `28E19FE10D70797542E12F296090C74293973E3BFFC7E5D9A466C187E6C4FC5C`。

- **启动修复**　早期入口缺失 9 个视图模块，仍引用旧界面的 Log 和 Archive。已重建与当前 XAML 配套的入口并恢复原生窗口、会话、渠道、连接和输入逻辑。此前将不同隔离目录的日志拼在一起，误把布局循环当作本次访问冲突的直接证据。新构建通过启动、重开和退出回归。
- **防止回退**　构建前的 [界面检查](../scripts/check-workspace.ps1) 验证 10 个源文件中的直接引用及视图模块接入。用旧入口副本验证过拦截效果。动态控件仍用 UI Automation 验证。
- **键盘与读屏标签**　输入框优先处理 Ctrl+Enter，Enter 单独换行。Ctrl+, 打开设置后聚焦当前选项卡，Tab 进入设置项，Esc 或返回按钮离开后恢复焦点。切换语言后同步更新搜索框的无障碍名称。详情栏支持拖动、方向键调宽、Home 复位和重开保留。
- **验证**　`pnpm typecheck`、`pnpm test:contract`、`pnpm test:server`（16/16）、`pnpm build:windows`、`pnpm test:windows`、`pnpm package:windows`、Release 原生测试和 `pnpm audit:windows -- -ApprovalTimeout` 均通过。解压版执行完整界面测试，审批真实等待超时。另在 Debug 与发布目录执行 `-LayoutOnly -Chords`，发布目录另测 `-TrayOnly`。详见[审计记录](AUDIT.md)。

- **独立复测**　`pnpm test:ui` 从头到尾通过。文件选择测试等待当前窗口的按钮可用，任务菜单在被系统收起时只重试打开，不重复执行归档或恢复。复核了 CSV 合计 850000 微美元及 Markdown 中的检查命令。

### 本轮 Release 离线演示截图

Windows 11 x64，168 DPI（175%），尺寸为有效像素。截图来自演示数据，未调用收费模型。

| 窗口 | 检查内容 |
| --- | --- |
| 1440 × 810 | [新建会话](screenshots/layout-home.png)、输入和三个快捷入口 |
| 1100 × 720 | [会话与检查](screenshots/layout-review.png)、[英文深色快捷键](screenshots/layout-shortcuts-en.png) |
| 510 × 740 | [侧栏抽屉](screenshots/layout-drawer.png)、[中文快捷键](screenshots/layout-shortcuts.png)及详情栏焦点返回 |
| 480 × 660 | [总览](screenshots/layout-narrow-Overview.png)、[收件箱](screenshots/layout-narrow-Inbox.png)、[产物](screenshots/layout-narrow-Artifacts.png)、[定时任务](screenshots/layout-narrow-Schedule.png)、[市场](screenshots/layout-narrow-Market.png)、[用量](screenshots/layout-narrow-Usage.png)、[设置](screenshots/layout-narrow-Options.png) |

下一阶段建议在干净的 Windows 11 普通用户环境验证安装与启动，补测其他显示缩放、真实输入法候选、讲述人和通知区图标。真实模型联调需单独授权。以下按轮次保留历史记录，旧哈希和进度估算仅对应当时版本。

## 上轮会话与检查记录

- 调整用户消息宽度、修复轮次图标和代码块标题。标注语言和原始行数，自动换行不增加行数。查看某轮检查详情时按报告在检查列表中的位置定位，展开首个带输出的失败项。
- 文件变更将路径和增删数分行显示，代码续行缩进。审批弹窗突出操作摘要，倒计时最后 20 秒变色，失效后禁用确认。默认操作仍是取消。
- `pnpm build:windows` 与 `pnpm test:windows` 通过。175% 缩放下使用独立演示目录核对[失败检查](screenshots/run-failure.png)、[展开日志](screenshots/run-log.png)、[文件变更](screenshots/run-changes.png)、[修复复测](screenshots/run-repaired.png)、[英文深色](screenshots/run-dark.png)、[510 宽度](screenshots/run-slim.png)和[审批弹窗](screenshots/run-approval.png)。
- [未签名 Windows x64 Alpha 测试包](../dist/AgentWorkspace-windows-x64.zip)通过 Release 原生测试和 `pnpm audit:windows` 解压回归。修复后回看首轮，失败日志展开，成功日志保持折叠。截图流程等待拒绝写入的任务结束后再关窗，复测正常退出。ZIP 的 SHA-256 为 `F8885B7F5DABE8C06F3A699288ADE8BEF26104DAA034C17D16B34BFCC13743AA`。
- 新增 `pwsh -File scripts/test-ui.ps1 -Executable dist/windows-x64/AgentWorkspace.exe -TrayOnly`，单独验证待审批时关窗、通过托盘回调恢复、取消退出与确认退出。确认后专属服务退出，重开显示“已取消”，无待审批写入，工作目录无变更。尚未手动点击系统通知区图标。
- 按页面与交互估算前端约 95%。下一步核对键盘焦点、快捷键和输入法候选期间的回车行为，继续补测其他 DPI 和讲述人。

## 上轮新会话、设置与市场

本轮在 175% 缩放下使用隔离演示窗口截取界面。中文浅色为 1270 × 780，英文深色为 1150 × 780，英文窄窗为 490 × 740。

| 页面 | 中文浅色 | 英文深色 | 英文窄窗 | 已核对内容 |
| --- | --- | --- | --- | --- |
| 新会话 | [浅色](screenshots/home-refresh.png) | [深色](screenshots/home-night.png) | [窄窗](screenshots/home-narrow.png) | 输入区与操作区之间增加分隔线，三个快捷入口等宽等高。空间不足时隐藏说明。首次截图发现英文入口换行，缩短标签后重拍并确认。 |
| 设置 | [浅色](screenshots/settings-refresh.png) | [深色](screenshots/settings-night.png) | [窄窗](screenshots/settings-narrow.png) | 语言、代码换行和动效分组显示，选中项加粗并用独立底色标明。 |
| 市场 | [浅色](screenshots/market-refresh.png) | [深色](screenshots/market-night.png) | [窄窗](screenshots/market-narrow.png) | 按开发、设计、文档区分图标颜色。预览中的卡片有描边，收藏使用实心星标。 |

- 首次解压回归在读取隔离数据库时遇到占用。渠道测试现等待专用服务退出并确认数据库存在，再扫描测试密钥。该项复测通过。
- 调试版原生测试通过。按页面与交互估算，前端约 94%。下一步检查任务执行期间的消息、代码、审批和变更视图，继续补测键盘焦点与窄窗。其他 DPI、真实输入法、讲述人和托盘尚待核对。

- 上轮[未签名 Windows Alpha 测试包](../dist/AgentWorkspace-windows-x64.zip)通过 Release 原生测试与 `pnpm audit:windows` 解压审计及完整界面回归。SHA-256 为 `CD6889C0466198F5D4149093ED621CED8F071072F05BE9C9A5D2C4A18C5442E3`。

## 上轮定时草稿与模板收藏

- 在 Windows 客户端按用户数据目录分别保存计划草稿和模板收藏。支持修改、删除、取消收藏与重启恢复。保存前先写入临时文件，写入失败保留原文件和编辑内容。两份文件独立读取，遇到未知格式会提示并保护原文件。
- 计划编辑支持 Ctrl+S，模板搜索框支持向下聚焦、Enter 预览、Esc 收起。定时计划只保存草稿，不触发调度。计划内容是本地明文，收藏只保存模板标识。
- `pnpm build:windows`、`pnpm test:windows` 和 `pwsh -File scripts/test-ui.ps1 -ListsOnly` 通过。T17 在 520 × 720 窗口中核对一周预览与收藏入口，跨重启读取中文、表情、多行内容和时间，验证锁定文件后的重试、移除、取消收藏、模板 Enter 与 Esc 以及未知版本保护。首次测试等待收起的侧栏状态超时，改为先展开侧栏再读取。
- Release 原生测试及 `pnpm audit:windows` 通过。解压版完整界面回归包含本轮草稿、收藏和窄窗专项。当时的[免安装 Alpha 包](../dist/AgentWorkspace-windows-x64.zip)的 SHA-256 为 `5E41B7500B5BE1F6C07864340B968A953B52A6A44FF615E1C3F895E9203F5D34`。
- 按页面与交互范围估算前端约 92%。下一步集中检查会话、设置和模板页的中英文窄窗布局、焦点和快捷键。Ctrl+S、真实输入法、其他 DPI、讲述人和托盘仍待实测。

## 上轮渠道编辑与断线恢复

- T08 在本机模式新增渠道、编辑、校验地址、更新密钥和取消编辑。断开时保留非敏感字段，清空密钥并提示重新输入。已绑定任务的配置由服务端保护，修改配置需另建渠道，单独更新密钥仍可用。
- 已通过生产服务构建、类型检查、契约和 16 项服务端测试。Windows Debug 原生测试和独立渠道回归通过，包含重启后再次修改模型、保存并回读。渠道列表和请求使用不同字段表示同一个渠道，原生测试核对两者使用相同的凭据名称。
- 隔离模式只读写进程内测试密钥，检查临时数据文件中没有样例密钥。常规模式优先使用 Windows 凭据管理器，写入失败会提示仅本次运行可用。更换版本只回收旧的内存副本，旧版系统凭据不会自动删除。
- T16、T21 单独关闭隔离副本的事件流，客户端暂停发送。重连后同一服务进程继续工作，未发送的草稿保留，修复后只出现预期的两份检查证据。
- T17 完整 `pnpm test:ui` 已通过，覆盖代码折叠、换行及动效偏好、最小化恢复、英文启动和模板预览。此前测试在搜索更新前可能点到旧卡片，已改为等待结果数与列表一致再检查预览正文。
- 实机截图见 [保存反馈](screenshots/channel-saved.png) 和 [编辑渠道](screenshots/channel-edit.png)。

- `pnpm package:windows`、Release 原生测试与 `pnpm audit:windows` 通过。解压版复测完整界面流程，扫描 201 个文件，核对 114 个已加载模块。上轮未签名 Windows x64 测试包的 SHA-256 为 `DD4E1F283ABCFABA12042BC92FF266F399B7360B9495A2D5C8167243B42E0AE6`。
- 上轮按页面和交互估算前端进度约 90%。真实输入法、其他缩放比例、讲述人、托盘、真实模型和干净 Windows 环境仍待验证。

## 上轮记录

- 修正并清理启动诊断路径中的临时阶段标记，保留未处理异常日志。隔离演示启动和 `.tools/shot8.ps1` 全流程均以退出码 0 完成，未再次复现历史 `Microsoft.UI.Xaml.dll 0xc000027b` 崩溃。
- 通过 `pnpm build:windows`、`pnpm typecheck`、`pnpm test:contract` 和 `pnpm test:server`。发布前的 `pnpm audit:windows` 通过，扫描 201 个文件，确认原生 WinUI、114 个模块、私有 Node、loopback 服务和 UI Automation 流程。
- `pnpm package:windows` 已重新生成 [AgentWorkspace-windows-x64.zip](../dist/AgentWorkspace-windows-x64.zip)，SHA-256 为 `36A00ED0851781961F0BE573311302334FB9FE44172A092534CB093559C4CA71`。这是未签名免安装 Alpha 包。
- 本轮修复渠道编辑表单的布局问题。渠道名和模型名原先没有列定义，现已明确分成两列，避免输入框叠加。重新编译、`pnpm test:windows`、`.tools/shot8.ps1`、`pnpm test:ui`、`pnpm package:windows` 和 `pnpm audit:windows` 均通过。发布审计仍扫描 201 个文件并验证 114 个已加载模块。
- UI 自动化完整回归在发布审计中通过。修复窗口恢复和坐标重试后，独立直接运行 `pnpm test:ui` 也已完整通过。
- 已增强 `scripts/test-ui.ps1` 的窗口恢复和坐标重试逻辑。随后单独运行 `pnpm test:ui` 完整通过，覆盖会话、设置、预算、审批、重连、文件选择和历史恢复。

## 总结

M1–M6 的 P0 代码路径已实现并完成离线回放、生产 Nitro、原生 Windows、UI Automation 和发布包审计。阶段状态仍按验收限制标记，不能把离线 fixture 结果当成真实供应商或干净系统验收。

## M1 通过，边界限制保留

- pnpm build:server、pnpm typecheck、pnpm test:contract、pnpm build:windows 和 pnpm test:windows 已通过，共享中文事件样例。
- pnpm test:server 在临时中文空格路径验证真实 Git、SQLite、Nitro、进程和 SSE。T02 通过，两个分支与目录不同，主目录脏内容保持原样。
- T03 服务端重启和 UIA 点击通过。T21 的无认证、过期、Origin、重放创建和其他回环边界已由回归覆盖。

## M2 通过，Codex 真实联调完成

- T04 回放测试和本机 Codex CLI 0.171.0 initialize / initialized 握手通过，没有启动 thread 或产生费用。
- T05 approval.server.test.mjs 通过跨任务、重复批准、拒绝不写文件、两并发和取消排队。approval-timeout.test.mjs 实际等待约 125 秒，审批过期、迟到放行和中断确认通过。
- T06 的 Codex 部分通过。已授权的两轮真实 CodeProxy 调用完成文件新增、Diff、原会话读回和用量核对。后续收费测试须另行授权。

## M3 部分通过，真实 Claude 未验证

- T07 回放、并发、排队取消和原生 ConPTY 中文、任务目录、调整尺寸及测试中的 Ctrl+C 路径通过。完整 ANSI 颜色、IME 和全部交互终端体验仍未完成。
- T08 两种协议、本地兼容端点密钥隔离、Windows 凭据、拒绝授权、错误摘要与导出检查通过。真实 CodeProxy 链路通过。临时安装的 Claude CLI 已验证回环端点，真实模型待测。并排参考栏支持切换焦点。

## M4 验收项通过

- T09、T10、T11 合成金额、缓存、高水位、重放、新周期、80% 提醒、上限阻断和 1.02 完整记录通过。
- T12 跨日/月、迟到账单、预算追加、时限、订阅无价格、多任务争用和中断后迟到用量回放已测。金额为软预算，缺价时拒绝金额限额。

## M5 验收项通过

- T13 覆盖缺程序、超时、取消、非零、成功和未配置检查。
- T14 未跟踪、未暂存、检查定义变化、过期、人工确认和 Markdown 导出通过。
- T15 自动修复保留目标和初始报告，重复错误、重试次数及超预算规则通过。注入旧运行迟到事件后，新报告和人工结论保持不变。服务端含审批超时回归 56/56 通过。

## M6 部分通过

- 中英文切换、明暗主题、断线重连、关闭重开、费用、审批、人工验收和发布审计已由 UIA 与 audit:windows 验证。
- audit:windows 最近一次扫描 206 个文件，确认原生窗口、私有 WinUI、118 个模块、私有 Node、loopback 和 401。包为未签名免安装 ZIP。
- 已在独立 Windows 11 x64 普通账户下验证免安装 ZIP 和微软拼音输入。其他 DPI、Narrator、真实 Claude、VS F5、MSIX、代码签名和自动更新尚未全部验证。

## M6 前端优先迭代 · 2026-12-22

本轮以 Windows 原生客户端为主。主窗口默认浅色，支持深色和跟随系统。侧栏与历史导航可在页面和会话间切换，保留窗口内的输入草稿。下列截图来自 Release 离线演示，演示数据不代表真实模型调用。

| 页面实测截图 | 交互与数据范围 |
| --- | --- |
| [新建会话](screenshots/session.png) | 选择项目、Agent、目标，快捷建议和模板填入输入框，等待用户发送。 |
| [总览](screenshots/overview.png) | 从本机服务读取任务，支持列表、看板、状态筛选和回到具体会话。收件箱打开待处理视图。 |
| [产物](screenshots/artifacts.png) | 六种起草模板、最近检查文件及任务变更。手选文件只在本次窗口引用路径。 |
| [定时任务](screenshots/schedule.png) | 六种示例、名称和时间校验、编辑和移除。草稿保存到本机，不执行调度。 |
| [市场](screenshots/market.png) | 八种本地模板、搜索、分类、详情、本机收藏及应用。未接入插件安装。 |
| [用量](screenshots/usage.png) | 本机账本按本地日期和会话筛选，支持按 Agent、项目和模型查看分布、运行明细及 CSV 导出。 |

- 本轮通过 pnpm typecheck、test:contract、test:server（14/14）、build:windows、test:windows、test:ui、package:windows 和 audit:windows。ZIP 的 SHA-256 为 `E8B5335E487920674EEF71F83360242C5E98CD829A43E233A450BC5F6EC5E653`。
- 175% 缩放下实测 1360、820、640 和 510 宽度，覆盖窄窗菜单、计划表单、图表和单列产物。UIA 覆盖导航、预填、非法时间、搜索、收藏、文件变更、会话草稿、用量、人工验收和重连。CSV 保存对话框、文件选择和移除确认未做自动化验证。新增页面部分文案仍为中文。

## M6 会话与设置迭代 · 2026-12-23

以下截图取自本机 175% 缩放下的 Windows Release 离线演示。浅色窗口为 1360 × 810，深色窗口为 1100 × 790。

| 页面实测截图 | 已验证的操作和显示 |
| --- | --- |
| [会话与检查](screenshots/conversation.png) | 分轮显示回复、返工、代码和本地时间，展开变更文件，跳转右栏查看检查和 Diff。 |
| [深色会话](screenshots/conversation-dark.png) | 跟随最新消息时，缩小窗口后仍完整显示预算提示和任务设置入口。 |
| [第三轮续聊](screenshots/followup.png) | 离线示例再次运行故意失败的计费检查。达到软预算后显示预算上限，重开保留三轮历史。 |
| [通用设置](screenshots/settings.png) | 支持浅色、深色、跟随系统、语言切换和快捷键说明，另有项目、模型与渠道、当前任务分区。 |
| [任务设置](screenshots/task-settings.png) | 从提示直达当前任务，查看预算和时限，返回会话保留五行草稿。 |

服务端会话按任务和序号分页，每页最多 256 条事件。历史查询、审批关联和工具事件见 [接口契约](../contracts/v1/README.md)。客户端区分正文、命令输出与工具进度，支持加载早期消息、跳回最新消息。修复跨页打开收件箱时的崩溃、设置页按钮裁剪及预算中止误报为取消的问题。

- pnpm typecheck、test:contract 和 test:server 通过。服务端 15/15，含 513 条事件跨页顺序、任务隔离、工具协议和预算状态。
- pnpm build:windows、test:windows、test:ui、package:windows、audit:windows 通过。原生测试含多段与未闭合代码块解析，UI Automation 覆盖草稿、检查、历史恢复及服务重连。为保留用户剪贴板，仅验证复制按钮可用，未实际复制。
- 本次历史构建的 SHA-256 为 `9E27788353647F6E4AD1B47090CD5B5FF644079C5F20FDF4CD086F0B99272A44`。打包遇到 Windows 清单写入错误 c101008d，加入有限重试后完成构建，解压审计通过。

## M6 导航、菜单与偏好 · 2026-12-23

- 统一侧栏选中态和演示标识。页面切换、侧栏展开使用 155 毫秒原生动画，遵循 Windows 动画设置。新增 Ctrl+B、Alt+←/→ 和 Esc 操作。会话工具栏的“…”及任务右键菜单提供重命名、设置、检查、变更、归档与恢复。
- [设置](screenshots/settings.png)中的外观、语言及窗口状态保存在各自数据目录的 window.json。记录侧栏、常规尺寸和最大化状态，打开时按工作区尺寸限制并居中。已测试英文重开、系统主题与侧栏值写入、损坏文件回退。
- 补充中英文资源，两套各 176 项。保留用户输入、任务名称及已创建草稿的语言。175% 缩放实机截图包括[移除草稿确认](screenshots/remove-plan.png)、[深色英文设置](screenshots/settings-en.png)、[英文市场](screenshots/market-en.png)、510 宽度的[总览](screenshots/overview-compact.png)与[用量](screenshots/usage-compact.png)。
- pnpm build:windows、test:windows、test:ui、package:windows 和 audit:windows 均通过。Debug 和解压后的 Release 均验证菜单重命名入口、归档恢复、草稿取消及移除、中英文模板、系统文件选择与两种保存对话框。测试确认中文空格路径导入后仍可查看任务变更、CSV 合计为 850000 微美元、Markdown 有 node --test 记录。
- 本轮历史 ZIP 的 SHA-256 为 `FCC5AAA72D803B17D71D77715544F62185C3A19608C1B9906632CBDD662A18F8`。
- 本次未调用真实模型。快捷键组合、右键实际鼠标操作、跨屏最大化恢复和动画效果尚未逐项实测。部分异常提示仍为中文。定时草稿、市场收藏仍仅窗口内有效，未接入自动调度或插件安装。

## M6 键盘、日志和断线恢复 · 2026-12-23

- 搜索框支持方向键选择、Enter 打开、Esc 清空。会话快捷发送限定在输入框内，输入法组合和打开的弹窗优先处理按键。终端 Enter 提交命令，避免按住重复执行。修复市场筛选时原有模板按钮失效的问题。
- [终端历史](screenshots/terminal-reading.png)每 60 毫秒合并界面更新。上翻后暂停跟随，点击“最新输出”返回底部。保留最近约 64,000 个 UTF-16 代码单元，截断避开代理对。会话按 90 毫秒合并事件刷新。[超长草稿](screenshots/message-limit.png)在发送前提示分段，保留全文。
- [断线提示](screenshots/offline.png)在侧栏折叠时仍可操作，保留草稿和原布局，重连不自动重发或审批。服务仍在运行时尝试重新订阅，进程退出后再启动服务。宽度小于 740 时，[会话](screenshots/offline-narrow.png)与[详情](screenshots/offline-details.png)单栏切换。已在 175% 缩放、600 × 760 窗口验证返回时草稿保留。
- 本轮 pnpm build:windows、test:windows、test:ui、package:windows、audit:windows 通过。原生测试覆盖一万次追加与字符边界。最终 ZIP 解压回归覆盖 140 行 ConPTY 输出、向上翻阅后追加与回到底部、160 行含中文与表情的续聊、超限草稿、搜索键盘操作、侧栏折叠时杀停测试服务、恢复及重开。本轮历史 ZIP 的 SHA-256 为 `669EA3D9CC32DBC17384196B1B3A04A38C74808B7B1F09DB5048A1E52F441C12`。
- 未调用真实模型。本轮未单独模拟进程存活但 SSE 断开的路径及协议不兼容。组合快捷键和真实输入法候选仍需实机核验。终端保留有限历史，完整 ANSI 交互仍待补齐。

## M6 原生界面、变更预览与工具审批 · 2026-12-23

本轮在 Windows 11 的 175% 缩放下运行解压后的桌面端做回归，另用同版 Release 演示窗口更新 28 张截图。

| 页面 | 变更及验证 |
| --- | --- |
| [新会话](screenshots/session.png) · [深色](screenshots/session-dark.png) · [小窗口](screenshots/session-compact.png) | 统一原生标题栏和侧栏，移除重复产品名，使用 XAML 绘制纸飞机。发送按钮改用上箭头，保留可访问名称。490 × 560 下收起插图，保留输入区和快捷提示。 |
| [总览](screenshots/overview.png) · [产物](screenshots/artifacts.png) · [定时任务](screenshots/schedule.png) | 点击数量切换筛选，再次点击回到全部未归档任务。待审批项显示相关操作。看板按状态着色，产物保留分类型插图，计划示例显示周期与时间。 |
| [市场](screenshots/market.png) · [窄窗英文](screenshots/market-compact.png) | 8 个模板按图标和说明排列，按内容宽度切换双列或单列。已回归筛选、收藏、搜索和预填。 |
| [会话](screenshots/conversation.png) · [变更](screenshots/changes.png) · [终端](screenshots/terminal-reading.png) | 右栏区分检查、文件和终端。文件可展开或收起，显示增删、行号及原文。原生测试覆盖多段变更、空格路径、中文、删除、二进制后跟文本、文本中包含差异标记。 |
| [工具审批](screenshots/approval.png) · [二次确认](screenshots/approval-confirm.png) · [写入结果](screenshots/approved.png) | 展示来源、分支和摘要。确认窗口默认取消，提交前重新核对连接、任务、运行、请求及有效时间，服务端照常校验版本。演示 B 取消后可再次审批，允许后看到 messages.md，拒绝时确认工作目录没有变更。 |

- 预览最多显示 40 个文件、共 320 行、每文件 80 行。遇到超过 1600 个 UTF-16 代码单元的行会提示切换原文。服务端截断时会提示，计数只覆盖返回部分。未改动服务端文件过滤或快照计算。
- 本轮 pnpm build:windows、test:windows、test:ui、typecheck、test:contract、test:server（15/15）、package:windows、audit:windows 通过。审计验证 201 个文件和 114 个加载模块。ZIP 的 SHA-256 为 `4EA3B339B6577645AF36B650CD4752A80D7A62469815F79442064837D19B3953`。
- 本轮未进行收费模型调用，未单独复测 120 秒审批过期、跨屏标题栏拖动、高对比度或其他 DPI。定时任务仍是当前窗口的计划草稿，市场仍使用本地模板。T01–T22 按下表保留未验证项。

## M6 会话排版、任务预算与确认弹窗 · 2026-12-23

本轮继续使用 C++/WinRT、WinUI 3 和 XAML。任务费用读取共享接口 `GET /api/v1/usage?taskId=…` 返回的金额和未定价记录数，计费、预算阻断和审批判定仍由服务端负责。

| 实机页面 | 交互与测试 |
| --- | --- |
| [浅色设置](screenshots/settings.png) · [深色英文](screenshots/settings-en.png) | 四个设置分区，三种外观预览，双语切换和键帽式快捷键。修复宽窗内容向右偏移的问题。设置和详情切换遵循系统动画偏好。中英文资源各 179 项，键名一致。 |
| [会话](screenshots/conversation.png) · [深色会话](screenshots/conversation-dark.png) · [变更](screenshots/changes.png) | 消息支持标题、列表、引用、加粗及行内代码。可切换代码换行，按检查序号和时间查看日志。自动化已展开首轮日志并核对断言错误，返工后显示通过。 |
| [当前任务](screenshots/task-settings.png) · [窄窗](screenshots/task-settings-compact.png) · [超限](screenshots/task-over-budget.png) | 预算和时限在窄窗纵排。演示首轮及返工合计 0.85 美元，续聊后累计 1.65 美元，1 美元软预算下显示 165%。调整为 2 美元、120 秒后显示 82%（取整），重开设置核对保存值。金额和时限非法时不可提交。 |
| [审批确认](screenshots/approval-confirm.png) · [请求失效](screenshots/approval-expired.png) · [移除草稿](screenshots/remove-plan.png) | 审批倒计时每秒更新，默认取消。测试覆盖取消、允许、拒绝、过期和确认期间服务断开。过期和断线后确认按钮禁用，未写入文件。手动导入文件也使用原生对话框，验证了含中文及空格的完整路径。 |

- pnpm build:windows、test:windows、test:ui、typecheck、test:contract、test:server（15/15）和 package:windows 通过。Debug 与 Release 原生测试覆盖 Markdown、金额换算、四项单价校验、Diff、中文终端与共享契约。未联网调用真实模型。
- `pnpm audit:windows -ApprovalTimeout` 通过，解压后验证了 201 个文件、114 个已加载模块、独立的 120 秒超时和审批中断线恢复。ZIP 的 SHA-256 为 `9B07DF33A04365515E116DC12D632DA7F901A69BC56F3B4B7349B6B2DCA0F2F2`。
- 文本只解析有限的 Markdown 语法。单个正文块超过 32000 个 UTF-16 代码单元或 384 个文本片段时回退为纯文本。HTML 和 URL 不执行。为保留剪贴板，未实际点击复制。演示不显示供应商单价输入框，单价解析由原生测试覆盖。
- 实机缩放为 175%。请求失效截图取自 Debug，其余本节截图取自 Release 离线演示。其他 DPI、真实输入法、Narrator、干净系统和真实模型仍待验证。定时计划与市场收藏仍为窗口内数据。

## M6 新会话、侧栏和输入体验 · 2026-12-23

本轮维护 Windows 原生客户端，服务端接口和数据格式没有变更。实机截图使用 175% 缩放和隔离的离线演示数据。

| 页面 | 变化和验证 |
| --- | --- |
| [新会话](screenshots/session.png) · [深色](screenshots/session-dark.png) · [英文](screenshots/session-en.png) | 原生 XAML 绘制纸飞机、山峰和日出。首页按正文可用高度缩小或收起插图。将项目、分支、Agent 和发送按钮放到同一行。窗口较窄时隐藏分支，任务页标题仍可查看分支。 |
| [侧栏](screenshots/overview.png) · [任务历史](screenshots/conversation.png) | 新的线条图标和选中标记，向辅助技术提供当前页面信息。最近任务可折叠，搜索时展开，清空搜索恢复列表。折叠状态只在本次窗口有效。 |
| [490 × 560](screenshots/session-compact.png) · [聚焦草稿](screenshots/session-draft.png) · [480 × 420 多行输入](screenshots/session-small.png) | 工具栏保留项目、Agent 和发送按钮。点击三个快捷提示依次追加文本。空白草稿禁用发送，长草稿显示长度。会话记录、错误提示和连接状态仍由原有服务及客户端逻辑处理。 |

- 首次调试发现失焦回调将终端输入控件当作文字颜色来源，触发 WinUI 类型转换异常。改用独立的焦点边框后，自动化测试显式聚焦输入框、写入 16004 个 UTF-16 代码单元、验证计数和发送拦截，检查草稿完整保留。
- 已通过 pnpm build:windows、test:windows、test:ui、typecheck、test:contract、test:server（15/15）和 package:windows。界面测试还覆盖任务搜索、键盘导航、系统文件选择、终端滚动、审批时断线和重连。
- Release 原生测试和 `pnpm audit:windows` 通过。解压后复测 201 个文件和 114 个已加载模块，ZIP 的 SHA-256 为 `3B1BC83A525565B996451AE293BB41381DFB62676668D559FBEBFD1A5C1E0D0E`。
- 没有调用收费模型。未复测 120 秒审批超时、其他 DPI、真实输入法、Narrator 和高对比度。本轮仅调整主界面与交互，定时任务和市场收藏仍是窗口内数据。

## M6 总览、产物、定时任务和市场 · 2026-12-23

| 页面与实机截图 | 本轮交互 |
| --- | --- |
| [总览](screenshots/overview.png) · [单列筛选](screenshots/overview-filter.png) · [空状态](screenshots/overview-empty.png) · [窄窗](screenshots/overview-compact.png) | 统计卡可切换筛选，列表和看板都能保留筛选条件。全部视图展示未归档任务，归档筛选有独立列。空状态可返回全部或新建会话。 |
| [产物](screenshots/artifacts.png) · [任务变更](screenshots/artifacts-changes.png) · [文件定位](screenshots/artifacts-preview.png) · [窄窗](screenshots/artifacts-compact.png) | 六类格式配有原生 XAML 插图。按本机文件或任务变更筛选，文件名和 Git 状态分开显示。点击任务文件，若最新预览的前 40 项中有同名路径则展开该文件，否则显示首项。导入本机文件只记录路径。 |
| [定时任务](screenshots/schedule.png) · [编辑](screenshots/schedule-editor.png) · [一周预览](screenshots/schedule-week.png) · [周日筛选](screenshots/schedule-filter.png) · [英文窄窗](screenshots/schedule-compact.png) · [移除确认](screenshots/remove-plan.png) | 每天、工作日、每周一和每周五四种周期按星期汇总。按本地时间排列，点日期筛选，再点取消。编辑期间隐藏示例，避免意外覆盖。 |
| [市场](screenshots/market.png) · [模板预览](screenshots/market-detail.png) · [英文](screenshots/market-en.png) · [窄窗](screenshots/market-compact.png) | 可从卡片星标或详情收藏。搜索和分类联动，显示匹配和收藏数量。收藏页移除当前模板会关闭其预览，无结果时可清空搜索回到发现。应用模板只追加到草稿。 |

- Debug 构建、原生测试、完整 UI 回归、TypeScript 类型检查、契约测试和服务端 15 项测试通过。补测看板筛选、文件来源隔离、第二个文件定位、无计划的周末、按日编辑、取消收藏和搜索重置。
- 首次解压测试在清理文件选择器的后台任务时中断。改为先接收测试结果，再只清理仍登记的同一任务，保留对文件路径、内容和导出金额的检查。
- Release 原生测试和解压版完整回归通过，扫描 201 个文件并核对 114 个模块。ZIP 的 SHA-256 为 `C4714C6BE8237F906C3E02F1CECCC209D647A27F7E0D740BAFB93A7450C554E7`。本次未重跑 120 秒审批超时用例。
- 本轮按前端优先推进，没有调整服务端接口。计划草稿、市场收藏和导入路径只在当前窗口内保留，无自动调度和插件安装。没有调用收费模型。尚未覆盖全新 Windows 用户、其他 DPI、真实输入法和 Narrator。

## T01–T22 状态

| 编号 | 状态 | 证据或限制 |
|---|---|---|
| T01 | 通过 | 首次建库、中文空格路径及重启恢复通过。服务端测试覆盖空仓库，原生窗口验证缺 Git、缺 CLI、无首次提交、切换项目恢复。干净机器单列 T18。 |
| T02 | 通过 | 从同一中文分支建立两个不同分支和 Worktree，核对提交号、文件内容和主目录脏改动。重复注册、过期版本、无效基准和双项目恢复通过。 |
| T03 | 通过 | 真实子进程输出、失败检查、修复、通过、UIA 重开和两份证据通过。 |
| T04 | 通过 | UTF-8 分块、续聊、工具审批、取消、迟到线程/回合、失败回合和审批回调异常回放通过。已安装的 Codex CLI 对本机模拟接口完成两轮流式对话。真实生成、续聊和用量证据见 T06。 |
| T05 | 通过 | 跨任务、重复、拒绝、取消和 120 秒过期测试通过。解压版审批弹窗在过期及断线后均禁用确认，未写入文件。 |
| T06 | 通过 | Codex CLI 0.171.0 已通过。Claude Code 2.1.358 使用用户现有 CodeProxy 渠道和 claude-sonnet-4-6，在隔离项目通过 Write 审批、文件和 Diff 核对、同 session Read 续聊及两轮用量记录。实际价格未知。 |
| T07 | 通过 | 双仓库收件箱跨项目定位到检查、准备失败和待验收任务，处理一项后其余两项保留。两套真实 CLI 同时接入回环模拟端点，Claude 等待审批时 Codex 独立完成。双栏焦点、双草稿、阅读位置、输出及审批隔离、第三任务排队取消通过。Win32 子进程确认工作目录、中文输入、Ctrl+C、旧版 39×23 → 39×17。当前开发版 39×20 → 39×14，切换 Shell、彩色输出和多行执行确认通过。副栏确认取消、拒绝、停止、允许一次、工作目录写入及切换后续聊和验收目标已通过离线专项。 |
| T08 | 通过 | 两端点模型、凭据和渠道隔离通过。Windows 跨进程读取、拒绝授权零请求、临时数据与报告扫描、异常摘要脱敏和真实 CodeProxy 链路通过。 |
| T09 | 通过 | 金额、缓存、未知价格、迟到账单和价格版本的合成测试通过。本机认证接口验证唯一请求匹配、冲突拒绝和重启后幂等。 |
| T10 | 通过 | 累计高水位、重放、迟到和新周期测试通过。 |
| T11 | 通过 | 80% 单次提醒、上限阻断和实际 1.02 完整保留通过。 |
| T12 | 通过 | 并发触发与主动下调日/月预算、跨日和跨月、追加、超时、无价只存时限通过。迟到账单为合成数据，中断后用量通过协议和服务端回放。客户端明确标示软预算。 |
| T13 | 通过 | 成功、非零、缺程序、超时、取消和未配置检查通过。独立检查停止、只读跳过和中断恢复留证通过。 |
| T14 | 通过 | 未跟踪、未暂存、检查定义变化、过期、人工确认和 Markdown 导出通过。验证逐项豁免、保留原失败和重验不继承。 |
| T15 | 通过 | 保留目标与旧报告，重试上限、权限拒绝、同错无变化和预算阻断通过。人工通过后注入旧正文、审批、工具、会话和用量，仅旧回合增记有效差额。 |
| T16 | 通过 | 归档保留文件，单独清理前校验目录、占用、工作区变化与合入状态，重启不重放删除。服务强制结束后中断归档、重连、重开和历史保留通过。仅断开事件流后恢复草稿、原服务进程和两份检查证据已验证。 |
| T17 | 部分通过 | 中英文、主题、导入导出、100%、125%、150%、175%、200% 单屏缩放、窗口尺寸、标题栏拖动、最大化还原、长消息与终端滚动、方向键、Tab、Enter、Esc、Shift+Enter 和五种 Ctrl 组合键已验证。独立系统微软拼音候选、选词、换行通过。单屏 175% 五分钟驻留及长命令审批通过。跨屏需第二块活动屏幕。 |
| T18 | 通过 | 独立 Windows 11 x64 标准账户断网，从资源管理器双击中文空格路径中的候选包通过。验证依赖提示、私有运行时、回环 API、SQLite、凭据、ConPTY、退出、Git 任务及重启恢复。CLI 前提见 INTEGRATIONS.md。 |
| T19 | 通过 | 依赖、模块、进程树、无跨端 UI 和服务退出审计通过。 |
| T20 | 通过 | CLI 手选、服务崩溃、断线和回收通过。托盘回调与真实通知区自动化左、右键点击均通过，已核对恢复、取消和确认退出。临时凭据失效时拒绝请求，UIA 名称和键盘审批通过。Windows 讲述人语音回顾确认审批弹窗、默认取消、焦点返回和拒绝。 |
| T21 | 通过 | 回环、认证、Host、Origin、端口重试、commandId 去重、SSE 游标和单独断流重连测试通过。 |
| T22 | 通过 | 新目录中的私有 Node 与 Nitro、共享契约、旧库备份升级、异常恢复、双项目、检查和发布文件扫描通过。两款 CLI 启动参数和环境、真实终端子进程环境通过隔离检查。独立干净系统见 T18。 |

## 下一项可执行工作

1. T17 的 100%、125%、150%、175%、200% 单屏缩放均已实测通过。连接第二块显示器后验证异倍率双屏往返。
2. 修复当前候选包完整 UI 回归中的可复现问题并重跑。候选包已生成，但完整审计尚未通过，不能作为最终交付。现有 scroll-review 包审计记录早于近期工作区改动，不能代替当前代码的最终包审计。
3. T06 的 Claude Code 真实两轮任务已通过。以后若更换 CodeProxy 渠道或模型，再重新核对 Anthropic 接口与实际账单。
4. 代码签名、MSIX 和自动更新属于对外分发准备，当前本机 Alpha P0 验收之外。

## 定时任务编辑器更新 · 2026-12-27

- 按 Kettu 示例调整原生编辑页，加入五种频率、权限范围、网络、参考目录、派生子 Agent、时限、保留数量和最近运行入口。浅色、深色与窄窗布局均使用 WinUI 控件。没检测到 Agent 时会显示原因，控件补充屏幕朗读名称。
- 首轮运行固定权限策略，保留提示词原始空白。Claude 与 Codex 真 CLI 连接仅限本机模拟接口的测试通过。Windows 到点触发与重启恢复通过；界面专项连续展开并选中同一项目 12 次，窗口继续响应。安全保留为可恢复归档，不移除任务数据。
- 之前默认并发测试因资源争用出现 5 项超时失败和 2 项取消。改为按文件串行的 `test:server` 后，完整服务端回归 86 项中 81 通过、5 跳过、0 失败、0 取消，耗时约 9 分钟。跳过项需要把本机 Claude CLI 加入 PATH。计划相关服务端用例也在本轮完整跑过。类型检查和契约测试通过。
- 此追加功能在 V3 P0 验收之外，不改变 T01–T22 既有状态。V3 前端页面原清单仍为 100%，T01–T22 为 21 项通过、1 项部分通过。

## 定时任务补齐 · 2026-12-27

- 这是 V3 P0 之外的用户明确追加功能，未改变 T01–T22 的验收状态。
- 原有计划页面只是本机草稿，不能触发 Agent。现在计划可启用或暂停，并在保存时固定项目、Agent、渠道和模型；旧版计划默认暂停，避免升级后意外运行。
- Outman 打开且本机服务已连接时按本地时钟每 15 秒检查。每天、工作日、每周一和每周五到点各创建一个独立任务。持久化当天触发标记，避免轮询或重启重复触发。到点立即显示创建中状态。关闭应用时错过的时刻不补跑。
- Codex 定时运行使用只读权限。Claude Code 沿用已有 CLI 权限和人工审批。没有发起真实模型调用。
- 验证：Windows Debug 客户端与原生测试程序编译通过，计划匹配、防重复和暂停条件加入原生断言；任务/运行请求构造也通过 NativeTests 检查。`node --test tests/schedule.server.test.mjs` 3/3 通过，隔离服务接受带服务商快照的 Codex 只读请求，也确认 Claude 沿用 CLI 默认选项；无 CLI 时二者均安全失败。`scripts/test-ui.ps1 -ScheduleOnly` 通过实到期触发、重启恢复和额外轮询后不重复创建；`-ListsOnly` 重启恢复专项通过；`scripts/test-windows.ps1` 完整原生测试退出码 0；`pnpm typecheck` 和 `git diff --check` 通过。
- Windows 定时器到期的实触发已通过隔离 UI 回归：先保存独立计划，再重启应用；核对启用状态恢复，到点后数据库中出现一个 Codex 任务，运行权限为只读。应用跨过额外 15 秒轮询后任务总数仍为 1。测试 PATH 中没有 Codex CLI，任务安全地在启动 Agent 时失败，没有模型调用。Claude CLI 的授权/审批路径和应用关闭期间的错过计划仍未实机验证。`-ListsOnly` 最终重启恢复专项通过。直接交互启动 NativeTests 在当前控制台返回 2，但仓库既有隐藏窗口测试脚本通过。

## M3 / M6 双栏独立交互 · 2026-12-26

- [双栏离线演示截图](screenshots/layout-parallel-approval.png)中，点击并排后提示如何选择第二个任务，输入框显示发送目标。副栏分别显示任务标题、状态、切换入口与审批摘要，直接允许、拒绝或停止时不切走主栏。共用一个发送框，点击副栏标题后切换到对应草稿和验收记录。
- 两栏复用审批倒计时、失效检查和停止逻辑，按任务 ID 禁用提交中的按钮。提交携带用户看到的任务版本、对应运行或准备 ID，由服务端校验。拒绝弹窗仅提供确认拒绝和取消。修复了按钮误转 TextBlock 引发的崩溃，以及停止请求完成后可能切回旧任务的问题。
- Release SplitWork 原生测试、控件检查、双栏和收件箱专项通过。两套临时工作目录在开发机离线演示下验证取消确认、拒绝、停止、允许写入、Shift+Enter 续聊、验收定位、草稿与滚动位置。实测终端 39×20 → 39×14、中文输入、Ctrl+C 和颜色输出。详见 AUDIT.md。
- 另用实际 Codex 渠道配置准备两个独立工作目录和两份运费示例草稿，往返切换后发送目标、可用状态和草稿正确。交给用户时运行数为零。此时尚未运行，后续实测结果见本页顶部。未重新打包或审计发布 ZIP。

## 2026-12-26 · Codex 真实链路复测

- 使用 `pwsh -File scripts/test-ui.ps1 -Configuration Release -Executable apps/windows/x64/SplitWork/outman.exe -CredentialSmoke -AllowPaidCodeProxy`，通过用户已保存的 CodeProxy 渠道和 gpt-6.3-astra，在一次性空仓库完成两轮真实调用。第一轮创建标记文件并在 Diff 中核实，第二轮续用同一 Codex 会话，从磁盘读取并返回相同内容。两个回合均正常完成，快速模式关闭。两轮分别记录 23,701 和 24,293 Token（含缓存读取），账单价格未提供，实际费用未知。
- 该测试验证了生产渠道和单任务续聊链路，不等于真实双任务并行或副栏审批验收。双任务实际执行见后续独立审计。临时工作目录和测试配置由脚本清理。
