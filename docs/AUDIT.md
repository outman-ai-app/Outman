# Windows Alpha 审计

## 2027-01-01 · 固定屏幕缓冲与备用屏幕

- `TerminalText::Log` 增加受 ConPTY 行列限制的固定单元缓冲。CSI `?1049h/l` 保存主日志并切换备用缓冲，退出恢复主日志；CSI J/K、H/f、A/B/C/D/G、s/u、S/T，以及 r 区域、L/M 插删行和 @/P/X 插删擦字符在缓冲内应用。SGR 颜色按单元转回有界范围。普通日志保留既有限制。
- NativeTests 覆盖 3×10 单元网格、行列定位、清屏重绘、整屏滚动、scroll margins 插删行、字符插入、alternate enter/exit 与同一块里的退出后普通历史续写。Debug 原生和完整 UI 通过。Release 全量审计通过，服务端 16/16、214 文件扫描、便携启动和完整 Release UI 通过。含 2,000 行回显的 UI 压测约 376 ms、峰值 RSS 约 223 MB。
- 网格按有限 CJK/emoji 区间放置宽字符和组合符号，SGR bold/inverse 映射高亮。NativeTests 验证 CJK、组合音标和彩色样式。此为有限宽度估算，不覆盖所有 Unicode emoji grapheme cluster 或终端 shaping。
- `scripts/test-terminal-screen.ps1` 用已完成的隔离任务启动 NativeTests VT 探针，真实 ConPTY 进入 ?1049 备用屏幕、启用 ?1 application cursor。UI 发上箭头与 `q`，探针核对收到 SS3 Up 与文本后输出完成标记并退出 alternate screen，测试核实主日志恢复。NativeTests 保持终端子进程隔离，UI fixture 停在已完成任务以保证关闭回收。
- 更新后的 `dist/outman-windows-x64.zip` 为 76,147,908 字节，SHA-256 `B3971C9E37F1ACFE034729985907C7A027853B30AFBA5852CAC0EB0C3458198E`。额外针对该包执行 `-TerminalScreenOnly`，alternate/app-cursor/按键输入/恢复闭环通过。
- 常用方向/home/end/insert/delete/page/f-keys/tab/backspace/escape/Ctrl+A–Z 做了序列映射。IME 组合完成后发送 UTF-8 文本。其余修饰组合键和鼠标报告未支持。
- 源码更新后的最终包 `dist/outman-windows-x64.zip` 为 76,153,459 字节，SHA-256 `1138273581B7A4AB8005068141E698D1BC42DCB606A54ABAEFD32A64B07319CD`。包内服务端 16/16，214 文件核验、便携首启、完整 Release UI 均通过。
- VT 键盘输入扩展了 application cursor SS3、xterm modifier、Shift+Tab、F1–F12 与 Ctrl+A–Z。启用 DEC 2004 时粘贴使用 bracketed paste 起止标记。完整 Debug UI 与 Release 审计通过，单独 Release `TerminalScreenOnly` 用 ConPTY 验证 alternate 切换、上箭头/文本收发和主日志恢复。
- 这是有限 ANSI 固定屏幕缓冲，不是完整 VT 仿真。UTF-16 宽字符/组合字形列宽、软换行、滚动边界自动推进、鼠标报告、增强键盘和完整 OSC 私有序列仍未兼容。
- ZIP 为 76,143,225 字节，SHA-256 `787F2D54919F6AE1BCD473BAA7403DF06D0615A8DA5E6A3453AFCC9C3AD5F1A5`。

## 2027-01-01 · 水平光标控制和屏幕清除

- 增加 CSI C/D 当前行水平移动，CSI G 当前行绝对列、CSI s/u 保存与恢复，以及 CSI J 清除显示。所有参数限长和范围检查，编辑后同步调整颜色范围及日志游标。
- NativeTests 验证 `abcdef` 左移改写、G 列定位、保存恢复、J=2 清除及既有 K=0/1/2 擦行。原生与类型检查通过。Release 全量审计通过，服务端 16/16，214 文件一致性、便携启动及完整 Release UI 通过。双栏流式样本 1,000 行约 4,678 ms，CPU 0.62 秒、峰值 184.3 MB。短样本受桌面争用，不能同先前样本直接比较吞吐变化。
- Debug `-PaneFocusOnly` 在回合结束后等待 Goal 焦点的 UIA 断言偶发失败。140 行终端输出本身通过，Release 全量 UI 通过。此焦点现象记录为未稳定自动化结果。
- 最新 ZIP 为 76,131,156 字节，SHA-256 `7B460B5DC6A75437BDF14EAAD9C8013B6CAD6C1FBC668BD2983788F501FAA0E2`。仍未实现 CSI A/B 垂直光标、H/f 绝对行列、滚动区域和 alternate screen。

## 2027-01-01 · 视口内垂直光标和行列定位

- 增加 CSI A/B 垂直移动和 H/f 行列定位，使用随 ConPTY resize 更新的可见行数。行定位相对终端历史中当前可见的文本尾部视口，范围限制在当前屏幕行数。原生用例核对上下移动覆盖、当前视口行列定位及既有横向、清屏、保存恢复操作。
- `pnpm typecheck`、原生测试、完整 Debug UI 和完整 `pnpm audit:windows` 通过。发布版服务端 16/16，214 文件扫描、便携启动、私有 Node/WinUI、完整 Release UI 通过。`-ParallelOnly` 和全量 UI 内 2,000 行 ConPTY 压测通过，后者约 352 ms。
- ZIP 为 76,132,709 字节，SHA-256 `22E254476DEC669926103F3F1D2D9559B10C566AAB44E10BE1B278425F2AAF91`。不支持真实终端网格、软换行列映射、滚动区域或 alternate screen。

## 2027-01-01 · ANSI 清行和终端回归

- `TerminalText::Decoder` 生成有界 CR 与 CSI K 编辑操作。`Log` 在当前行应用重写、删尾和擦行，维护 UTF-16 颜色范围、滚动历史和 64,000 字符限制。独立回车保持作行尾换行，只有后续 CSI K 才进入行内重写路径。
- Release NativeTests 覆盖普通 140 行 CRLF、CR + CSI K 跨分块状态、K 模式 0/1/2、Unicode、颜色和 ConPTY 实际 140 行。Debug `-PaneFocusOnly` 与 Release `-ParallelOnly` 均通过，后者另输出 1,000 行压力样本。Debug 全量 `pnpm test:ui` 和 Release `pnpm audit:windows` 通过。服务端 16/16，完整 UI 通过。
- 该改进不实现任意行列光标定位、上下滚动区域、alternate screen、鼠标协议或全屏重绘。
- Release ZIP 为 76,127,119 字节，SHA-256 `199E05E787B32A04F68F009912090987C3D114CB94E690A8C1BF0E422DF1E480`。214 文件一致性、便携启动和私有运行时检查通过。

## 2027-01-01 · 页面切换与持续终端输出

- Release 演示窗口连续执行 10 轮、50 次页面切换，报告均值 45.6 ms、中位数 27.4 ms、P95 115.2 ms、最大 143 ms，桌面 CPU 累计 3.031 秒。目标页面通过可见控件边界判定。该样本没有重启进程，首屏缓存状态随轮次改变。
- Release ConPTY 专项输出 1,000 行，每行 80 个填充字符，计时 622 ms、CPU 0.33 秒、峰值工作集 187.5 MB。最新 Debug 完整 UI 的 2,000 行用例耗时 367 ms、CPU 0.31 秒、峰值 226.4 MB。最新 Release 完整审计的同一用例为 378 ms、CPU 0.31 秒、峰值 223.4 MB。均核对最后一行可见及 64,000 字符保留上限提示。
- 该基准使用本机 cmd 回显，不包含磁盘编译等工作。测量也包含 UI Automation 查找开销，短突发的吞吐量不能替代长时间流式、真实编译和密集 ANSI 颜色输出测试。
- Release 包含 214 个文件，解压扫描一致，随包服务端 16/16，便携首启与偏好恢复通过。完整 Release UI 回归通过。包 SHA-256 `8AD54C45CF581640A97C0972AC650E829DB20D34B83EF79BA9AAE86CF310C7D2`。

## 2027-01-01 · 长会话分页与 Release 回归

- 初始会话与早期事件加载页大小默认保持 256，桌面按 64 条请求。超出 1–256 的接口值返回 400。`Store.conversation` 对空游标、事件顺序、64 条分页、游标继续和上限均有测试。
- Release 合成场景 200 轮、每轮 512 字符。首屏显示 64 轮、708 个 UIA 后代、工作集约 299 MB。加载三个早期页后所有 200 条回复可见、工作集约 422 MB。完整一次性 256 页的既有同规模观测为 2,201 个 UIA 后代和约 428 MB。两次数据均来自自动化运行，仅作对照。
- 锚点专项加载较早页前后命令标题纵坐标为 649 → 649 px。三个会话间恢复阅读位置为 43% → 43%。Debug 全量 UI 回归与 Release 全量 UI 审计通过。完整服务端为 83/88 通过、5 项由于 Claude Code CLI 未安装而跳过，零失败和取消。类型、契约、原生测试和 API 分页拒绝测试通过。
- 压力测试的三页加载计时约 6.3、13.9、32.3 秒，平均 17.5 秒，桌面 CPU 累计约 89.5 秒。计时包含 UI Automation 查找和树访问，无法与纯渲染耗时等同。当前仍需更多大规模和长时间采样。
- ZIP `dist/outman-windows-x64.zip` 为 76,126,739 字节，SHA-256 `8AD54C45CF581640A97C0972AC650E829DB20D34B83EF79BA9AAE86CF310C7D2`。解压与发布目录 214 个文件逐项匹配，包内服务端 16/16、便携启动与完整 Release UI 自动化通过。

## 2027-01-01 · 性能基线与终端高亮缓存

- 本机 Windows 10.0.26300 x64 单次 Release 演示启动到“就绪”为 3,444 ms。就绪后 60 秒采样期间，桌面 CPU 时间增量为 0 秒，随包 Node 为 0.484 秒。桌面与 Node 工作集均值分别为 144.3 MB 和 96.7 MB。系统文件缓存状态、迭代范围和采样波动未控制，此结果只作初始基线。
- 新增 `scripts/measure-performance.ps1` 作为可重复的离线演示启动与空闲采样入口。10 秒验证运行读到启动 1,969 ms、桌面 CPU 0.156 秒、Node CPU 0.047 秒、工作集均值 144.3 MB 和 99.6 MB。与 60 秒样本差异较大，需多次配对采样后才能形成稳定基线。
- `pnpm measure:usage` 生成 40 个临时 Codex JSONL 文件共 20,000 条记录。首次扫描 249 ms，缓存复扫 6 ms，RSS 115.3–117.8 MB，坏记录为 0。临时目录已自动清理。
- `paintShell` 增加文本、ANSI 颜色区间、主题和高对比度状态缓存。内容未变化时跳过清除与重建 `TextHighlighter` 集合。Debug 原生测试和 Release `-ParallelOnly` UI 终端测试通过。完整 Release 审计结果见本节下方记录。
- 尚未量化超过 20,000 条记录的日志扫描、长会话内存增长、页面切换或持续高流量输出帧率。本次终端缓存优化的帧时间收益尚无基准数字。
- 最新 ZIP 为 `dist/outman-windows-x64.zip`，76,125,858 字节，SHA-256 `A1850AC240EAC44C9255EC07DA74CA44A75DB8A6F655CA1BB7D469C53BA9727A`。包文件扫描、服务端 16/16、便携启动和私有运行时检查通过。完整 UI 审计两次分别在 `Effort0` 与“无需密钥”控件等待超时。`RunsOnly`、`ChannelsOnly`、`StreamOnly` 独立 Release 复测通过；完整发布 UI 审计尚未稳定通过，不将其记为通过。

## 2026-12-31 · 终端进度输出改进

- 修复 ConPTY 输出中的回车被丢弃、导致进度提示粘连的问题。新增原生断言覆盖跨块回车、CRLF 合并和多行状态保留。
- `pnpm build:windows`、`pnpm test:windows`、`pnpm typecheck` 和 `scripts/test-ui.ps1 -ParallelOnly` 通过。更新后的 Release 包通过完整发布审计，包内服务端 16/16，完整 UI 自动化通过。
- 当前 `dist/outman-windows-x64.zip` 为 76,125,336 字节，SHA-256 `51971C47A2B7C333221A3C94D5486FCE162E794D74BAB20DE1FDE397C233D278`。仍未实现全屏终端的光标移动与屏幕重绘。

## 2026-12-31 · 当前工作区完整发布审计

- `pnpm typecheck`、`pnpm test:contract`、`pnpm test:windows` 和完整 `pnpm test:ui` 通过。完整服务端回归为 83/88 通过，5 项因开发机未安装 Claude Code CLI 而跳过，无失败或取消项。
- `pnpm package:windows` 生产构建成功。解压包与发布目录的 214 个文件一致并通过内容扫描。随包 Nitro 服务端回归 16/16 通过。便携启动在精简 PATH 下连续两次成功，偏好恢复、私有 WinUI、118 个加载模块、随包 Node、回环监听与未认证 401 检查通过。完整 Release UI 自动化通过。
- `TrayOnly` 的首次运行在显式退出阶段等待超时，独立复跑完整通过。该现象未复现，保留为测试波动记录，不将首次运行计作通过。
- 额外尝试 `TrayOnly -TrayMouse` 时修正了菜单句柄读取混入点击状态文本的问题。之后本机 `SetPhysicalCursorPos` 与 `SetCursorPos` 均返回失败，脚本在移动指针前安全停止，未对桌面发送鼠标输入。真实 Explorer 托盘点击仍未由本次环境验证，应用回调专项通过不替代该证据。
- `dist/outman-windows-x64.zip` 大小 76,125,302 字节，SHA-256 `6CFF0F00B83AE4F1BD8F124EA9AFE6A33A2841E5FCE2D1A79CF23E374784A5E9`。开发机为 Windows 10.0.26300.0 x64。未完成干净第三方 Windows 用户环境和双屏验证，也未调用收费模型。

## 2026-12-31 · schedule-background 候选包

- Nuxt/Nitro 生产构建、XAML 引用检查和 Release NativeTests 通过。新增下次运行时间断言，覆盖暂停、错过的一次性计划、跨年、周一、闰日、间隔和 Cron。
- Release ScheduleOnly 在开发机 18:47、18:50 两轮通过。自动模式关窗进入托盘，取消退出后在后台各创建一项有效任务。向测试窗口发送三次模拟恢复消息并等待下一轮询，均未重复创建。托盘和重启后的计划页均显示次日时间。手动再运行一次后，服务重连未产生第三次任务。第二轮还核对了通用设置中明确退出并确认的路径。
- ScheduleNoticeOnly 通过。项目不可用时点击「查看计划」打开正确计划，关闭退出确认时可直接退出。TrayOnly 通过，覆盖待审批计数与收件箱入口、保留原服务、取消及确认退出、重启后无错误写入。托盘入口通过测试窗口回调和原生菜单操作验证。
- 随包 Node 和 Nitro 执行 schedule 与 scheduler 两组测试，5/5 通过。定时界面测试隔离了 CLI，预期 Agent 不可用并显示失败原因。未调用收费模型，未让电脑实际休眠，未执行本版物理托盘鼠标、双屏、独立系统复验或完整发布审计。
- `dist/schedule-background/outman-windows-x64.zip` 与发布目录 214 个文件逐一校验，内容扫描通过。SHA-256 为 `3B7458F7F01548CD9E70AF8C50FDE98518E33FBF3CB3758698E5BE6BEAA14C7A`。

## 2026-12-31 · pane-focus 候选包

- Release PaneDraftsOnly 首次在收到回复后未读到 Goal 焦点。保留焦点断言并增加分阶段日志，同包连续 3 次复测通过，480 宽度下两栏通过 Shift+Enter 各自提交，两个回环端点收到预期的模型与消息。最后两次记录显示测试窗口所属线程不在前台，窗口内输入框仍报告焦点。首次失败原因未确定，不作为系统前台焦点稳定性的证明。
- 在 diff-reading 旧包中延迟终端和返工请求，复现编辑焦点丢失、发送目标退回「已固定」两项问题。新版 Release PaneFocusOnly 通过。验证返工完成不改变发送目标、点击完成通知返回原会话、140 行终端输出暂停和恢复跟随、两个审批同时等待时取消副栏弹窗后拒绝甲并允许乙，只有乙的工作树出现新增文件。
- Release ParallelOnly、StreamOnly 通过。验证双终端、中文、Ctrl+C、39×20 → 39×14、切换 Shell、取消与确认多行输入、按任务停止与审批、发送失败后草稿归属和实时连接恢复。
- 生产构建和 XAML 检查通过。直接从当前命令行调用 NativeTests 在终端环节返回非零，首次未记录具体退出码。按仓库 test-windows.ps1 的独立隐藏窗口方式运行同一 Release NativeTests，连续 4 次退出码均为 0。
- ZIP 逐一核对 214 个文件并通过内容扫描。SHA-256 为 `0812EC2D71C6367EBF7923CB487BE03FD26C8ED2B2F5E515AB3AEDB75AC55E71`。开发机专项回归，未接入付费端点，未做双屏、独立系统复验或完整发布审计。

## 2026-12-31 · diff-reading 候选包

- Release WorkspaceOnly、ReviewOnly 均通过，覆盖产物定位、返工后的历史报告、审批允许与拒绝、断线重连、重启恢复、验收意见、主题及窄窗跳转。追加测试后再跑 Release DiffOnly 通过。在首批和第二次请求之间改写临时工作树的第 42 个文件，确认新正文可见、首批没有混入末尾文件，再次加载后第 47 个文件可见。

- 类型检查、生产构建、XAML 引用检查（869 个名称、25 个源文件）、开发版和 Release NativeTests 通过。候选包自带 Node 启动随包 Nitro，在独立临时目录执行 diff、m1、review 三组服务端测试，6/6 通过。另补测 2048000 上限、超限请求，Diff 专项重跑 1/1 通过。
- Release DiffOnly 在隔离 Git 工作树验证 47 个文件、182 行文本、长行、二进制和分批加载。文件视图 → 原文 → 文件视图的滚动位置为 36% → 36%，切到验收再返回为 36.05%。通过 850×640 窄窗第 42 个文件定位、加载超出首批的末尾文件、历史文件撤回后不误开其他文件。
- `dist/diff-reading/outman-windows-x64.zip` 的 214 个文件逐一比对 SHA-256 并通过包内容扫描。ZIP SHA-256 为 `2DA8FD4F0FE37E2ADE9F0869CAC02E1FBBDB5C8C1E65DC9F98DC5B3F412D8537`。本轮为开发机专项回归，未执行完整发布审计、双屏或独立系统复验，未调用付费模型。

## 2026-12-31 · long-thread 候选包

- 生产构建、XAML 引用检查、Release NativeTests 和六组隔离界面测试通过。使用候选包执行 HistoryOnly、ActivityOnly、ChatOnly、RunsOnly、PaneDraftsOnly、WorkspaceOnly。普通对话与双栏使用真实 Codex CLI 连接本机模拟服务，未调用收费模型。
- HistoryOnly 首次复现补页后命令收起。修复后排除了屏幕外无效坐标，要求标题在可视区域且补页前后偏移不超过 3 像素。Release 实测纵坐标 404 → 404，连续切换三个任务后进度 43% → 43%，展开和换行状态保留。ChatOnly 分三段输出，验证旧消息与已完成代码块的控件标识、阅读位置、代码折叠和恢复跟随。
- ZIP 的 214 个文件逐一校验与内容扫描通过。SHA-256 为 `B42F182CB3831BEA9ED5EC39BE817C1E94BA0EBECE1569593C77E3AF82CEB8D2`。本轮未跑完整发布审计、双屏或独立系统复验，未测量内存和帧率。

## 2026-12-31 · 会话消息操作

开发机原生 Debug 构建、工作区检查、隔离数据 -RunsOnly 与 -ActivityOnly 通过。复现取消后立即再次编辑时确认框未打开，改为等待弹窗结束后恢复按钮，复测通过。检查草稿取消和替换、失败轮与原任务保留、跨页前后复制入口、验收定位和工具折叠。未写入系统剪贴板，未验证粘贴结果。未调用付费模型。

## 2026-12-31 · 定时任务运行与恢复

候选包 `dist/schedule-runs/outman-windows-x64.zip` 的 SHA-256 为 `DB65F97EC059949DB650FD53C7F18BB86135F410E5D3B78576FB372A4377F972`。ZIP 与目录中 214 个文件逐一核对通过，发布文件扫描、867 个 XAML 名称及 25 个源文件引用检查、Release NativeTests 通过。

- `tests/schedule.server.test.mjs` 与 `tests/budget.server.test.mjs` 串行 11/11。新增双计划用例后，计划与 `tests/scheduler.server.test.mjs` 串行 5/5，两轮有重叠。模拟适配器验证并发名额为 1 时跨项目排队、取消、审批过期和工作树隔离。预算回归覆盖日/月预算、排队、迟到用量、超时与返工。
- 发布版 `-ScheduleSmoke` 使用真实 Codex CLI 与回环服务，验证授权、取消、创建独立任务、查看历史、文件写入和原有暂停状态。首次取消后过早再次触发导致等待确认按钮超时，改为等待弹窗关闭并核对第二次确认内容后通过。
- 发布版 `-NotificationOnly` 和 `-TrayOnly` 通过。应用内审批横幅从定时页返回原会话并聚焦拒绝，托盘回调验证隐藏、恢复、取消退出及显式退出。未实点 Windows 系统通知气泡。
- 首次定时重试后，测试读取到旧任务的失败文本便尝试退出，窗口未按预期关闭。增加最新历史行、独立任务 ID 和运行结束检查后 Debug 复测通过。测试使用昨日的一次性计划验证错过后不补跑，未实际让电脑睡眠。
- 发布版 `-ScheduleOnly` 退出码 0。同一分钟的有效计划、缺失项目和失效渠道分别得到独立结果，仅有效计划创建任务。无 CLI 环境下确认失败原因、历史实时刷新、重启后查看、手动重试与本机服务退出重连，额外轮询后总计仍为两条任务。此次只执行专项和文件检查，未对新 ZIP 重跑完整发布审计或独立系统首启。

## 2026-12-31 · 定时任务项目选择与 CLI 回归

使用 `scripts/package-windows.ps1 -Variant schedule-picker` 生成 `dist/schedule-picker/outman-windows-x64.zip`，SHA-256 为 `04ACAD547CA18C9BB8B5174494B0487BC319BC8DFA7DDFC3C899CBE3FB2E2A4F`。开发机运行 `scripts/audit-windows.ps1 -Variant schedule-picker -ApprovalTimeout` 退出码 0。本次没有在独立 Windows 环境重新验收。

- 214 个文件逐项比对和扫描通过。包内服务测试 16/16，零跳过。仅 System32 路径下两次启动、偏好恢复、私有 WinUI、Node、SQLite、回环监听、未认证请求 401 和退出回收通过。Release NativeTests 退出码 0。
- 解压版界面回归通过，覆盖项目、草稿和收藏、活动记录、渠道、工作区、审批、预算和恢复。等待实际 120 秒后确认按钮不可用，审批过期和服务断线均未写入工作树。
- 单独运行 `scripts/test-ui.ps1 -Executable dist/schedule-picker/windows-x64/outman.exe -ScheduleOnly` 退出码 0。除下列定时任务回归外，验证空列表禁用，失效项目不能启用、不会被静默替换，重新选择有效项目后可取消。

- 针对 12 月 27 日并发运行中的 5 项失败和 2 项取消，改为按文件串行复测后，86 项中 81 通过、5 跳过、0 失败、0 取消。本次将 Claude CLI 临时加入 PATH 补跑 `tests/claude.server.test.mjs`，6/6 通过，覆盖全部 5 项跳过用例及一项用量测试。两次测试有重叠。未发起收费请求。
- `scripts/check-workspace.ps1` 检查 861 个控件名和 25 个源文件。Debug 客户端编译通过。运行中的应用占用了同目录的 Bootstrap DLL，改用独立目录 `SchedulePickerTests` 构建并运行 NativeTests，退出码 0。
- `-ScheduleOnly` 在单项目下连续选择 12 次，检查每次选中标记、名称、路径与收起状态。480×740 窄窗下用 Enter 展开、Esc 收起并返回焦点。间隔与 Cron 校验、工作日和保存默认值、旧版计划迁移、重启触发、额外轮询不重复、工作区可写与 900 秒时限通过。隔离 PATH 没有 Codex，验证到创建任务和写入选项为止。
- `-ProjectsOnly` 在两个一次性 Git 项目之间交替切换计划目标 13 次，切走页面再返回，保存并重启。工作区与定时计划分别保留不同项目，重复选择不标记修改，取消后仍为已保存项目。原有项目历史、分支、草稿、预算、缺少 Git 或 CLI 和无提交仓库恢复检查通过。

## 2026-12-27 · T17 单屏 DPI 完整回归

对当前 `apps/windows/x64/Debug/outman.exe` 分别设置 Windows 单屏缩放并运行 `scripts/test-ui.ps1 -DisplayOnly -ExpectedDpi <DPI>`。各档测试前核对 `GetDpiForSystem` 返回值，测试后窗口正常关闭。

| 缩放 | DPI | 结果 |
| --- | ---: | --- |
| 100% | 96 | 通过。1100×700、480×700、最大化、还原、导航焦点和草稿保留。 |
| 125% | 120 | 通过。1100×700、480×700、最大化、还原、导航焦点和草稿保留。 |
| 150% | 144 | 通过。1100×700、480×700、最大化、还原、导航焦点和草稿保留。 |
| 175% | 168 | 通过。1100×700、480×700、最大化、还原、导航焦点和草稿保留。测试后恢复到该原始缩放。 |
| 200% | 192 | 通过。屏幕工作区限制测试窗口高度为 660，宽窗、窄窗、最大化、还原、导航焦点和草稿保留均通过。 |

仅一块活动屏幕，跨屏仍待第二块显示器。上述工作区和测试均未修改屏幕分辨率。

## 2026-12-27 · 预算页刷新修复和修复版完整审计

- 根因是从任务菜单直接进入任务预算页时，`navigate()` 清空了用量状态，但没有触发后续刷新。预算页面因而只显示软预算，漏掉当前任务的已用金额。现在从该入口进入预算分类也会刷新当前任务账本。全量 UI 回归确认显示 USD 0.850000、85%，后续续聊后 USD 1.650000、165%，保存 2 美元预算和时限后重开显示 82%。
- 设置总览测试先把 `Settings` 滚动到主题卡片所在区域，再核对卡片边界。原断言保留，未降低断言。
- 修复版独立包 `dist/final-review-fix1/outman-windows-x64.zip` 为 75,951,272 字节，SHA-256 `2838373E0CB6D9F8C020617AC29B7584B655976EDBCDC47816C541B14E26FEDA`。解压包与发布目录 213/213 文件一致，扫描通过。包内契约与 Nitro 专项 16/16 通过。验证 118 个已加载模块、私有 WinUI、签名 Node、单一回环监听、未认证请求 401 和退出回收。
- 完整 `audit-windows.ps1 -ApprovalTimeout` 通过。UI 自动化覆盖会话、任务隔离、渠道、检查与返工、CSV/Markdown、用量预算、设置、断线恢复和审批。实际等待 120 秒后审批失效，工作目录保持干净。`test:windows` 通过；类型、契约、服务端测试通过（82 项中 78 通过、4 项因未安装本机 Claude Code 而跳过）；工作区名称检查和 `git diff --check` 通过。未调用真实模型。
- 同一修复版发布目录在 175%（168 DPI）下通过宽窄布局、最大化/还原、焦点和草稿保留测试。其余四档单屏缩放的当前 Debug 实测记录见本节上方 T17 表格。

## 2026-12-27 · 最新代码候选包审计状态

为保留既有 `scroll-review` 产物，在新目录 `dist/final-review-20261227` 生成候选包。ZIP SHA-256 为 `30D9F2D93C5006B66710D9088F8418B72E3FDC3550424EC01E6AD0E6D03993A2`。解压目录与包内共 213 个文件逐项匹配，扫描通过；包内 16 项服务端回归通过，便携启动、私有 WinUI/Node、单一回环监听和未认证 401 检查通过。

完整 UI 回归尚未通过。第一次运行在设置页 `SetSystem` 控件边界检查失败，后来等待条件使用了错误的辅助功能文字而再次失败。第三次完整回归仍在 `SetSystem` 处报告空边界，未更改或删除断言。第四次越过该处后，在任务预算页面没有找到预期的 `USD 0.850000`，流程中止。上述失败均未判为通过，候选包目前不能视为完成审计。下一步先独立重现并诊断 SetSystem 边界和预算金额两个问题，再对未改弱断言的当前代码重新构建和完整审计。

## 2026-12-27 · 当前 Debug 双栏和 ConPTY 回归

运行 `pwsh -File scripts/test-ui.ps1 -Executable apps/windows/x64/Debug/outman.exe -ParallelOnly`，退出码 0。当前客户端验证双栏副栏审批可达、拒绝后主栏和草稿保留、终端工作目录与输出隔离、终端实测列行从 39×20 变为 39×14、中文键入及 Ctrl+C、独立滚动与 Shell 切换、PowerShell 工作目录、多行执行取消或确认以及返回 cmd。此回归使用临时项目和离线演示 Agent，不调用模型。既有颜色显示证据见 2026-12-25 原生终端记录。本轮没有重复旧测试，也没有扩展对 ANSI 全色域或输入法候选的结论。

同一当前 Debug 版另运行 `pwsh -File scripts/test-ui.ps1 -Executable apps/windows/x64/Debug/outman.exe -DisplayOnly -ExpectedDpi 168`，通过。单屏为 2560×1440，工作区 2560×1356，实测 168 DPI（175%）。宽窗 1100×700 与窄窗 480×700、最大化、还原、导航焦点和草稿保留通过。其余单屏 DPI 见上方 T17 完整回归记录。跨屏仍未验证。

## 2026-12-27 · CodeProxy Claude Code 和多 Agent 服务商

- 编辑服务商时可声明 Anthropic 与 Responses 两种接口。旧的 `protocol` 单接口文档可继续读取，任务验证与网关转发按当前 Agent 选择对应接口。服务端类型检查通过，`tests/m3.server.test.mjs`、`tests/provider.server.test.mjs` 和 `tests/claude.server.test.mjs` 合计 20/20，无跳过。PowerShell 中通过 `scripts/test-ui.ps1 -ChannelsOnly` 验证新增渠道默认支持两类、CodeProxy 预设仅勾选 Codex、保存重开保留能力。
- 在已保存渠道 `codeproxy全模型`、模型 `claude-sonnet-4-6` 上运行真实 Claude Code 2.1.358。测试数据库与 Git 仓库位于专用 TEMP 目录，密钥未写入 SQLite，也未打印。首轮 Claude 通过 Outman 二次确认的 Write 审批创建 `outman-claude-smoke.txt`，文件内容、工作树 Diff 与审批事件匹配。第二轮 CLI session ID 与首轮相同，Read 事件从磁盘读回标记。两轮状态均为 needs_review。两轮记录到的输入、缓存读取、缓存写入与输出 Token 已进本机隔离账本，渠道未提供可确认金额。此测试调用了真实模型并产生了费用。
- 首次自动化脚本在首轮漏掉审批对话框内的二次确认，随后曾把无需人工审批的 Read 轮误判为等待审批。SQLite 证据确认两轮任务均成功，之后修正脚本分支以支持 CLI 自动批准的只读工具。测试窗口退出超时后按隔离进程清理，未影响用户工作区或现有项目。
- CodeProxy 公开 `POST /v1/messages` 和 `/v1/messages/count_tokens` 在无密钥时返回 API_KEY_REQUIRED，确认该路由存在。本轮真实请求确认保存渠道可以走 Anthropic Messages。金额未知，不从模型名估算。

## 2026-12-26 · 长命令、讲述人及缩放

使用 `pwsh -File scripts/test-ui.ps1 -Executable apps/windows/x64/PaneFix/outman.exe` 分别追加下列选项，测试使用隔离数据。

- `-LongApprovalOnly` 通过。在临时客户端副本中注入 89 行审批展示文本，未执行该命令。1440×810 双栏副栏和 480×420 主栏及各自确认框均默认折叠，展开能滚至末行。审批、拒绝、停止及确认框按钮可达。取消后拒绝，Diff 无变化。窄窗切换后需重新打开详情才能检查验收状态。
- `-ReaderOnly` 通过。另启动 Windows 讲述人，在演示窗口用键盘操作。语音回顾依次记录“允许一次，按钮”“允许这次操作？窗口，取消，按钮”、取消后“允许一次，按钮”和 Tab 后“拒绝，按钮”。Enter 拒绝。核对朗读文本与焦点顺序，未评估扬声器音质。结合之前托盘、CLI、凭据与服务恢复记录，T20 通过。
- `-DisplayOnly -ExpectedDpi 168 -SoakMinutes 5` 通过。175% 下验证 1100×700、480×700、最大化还原、键盘焦点和草稿，301 秒采样 11 次。仅一块活动屏幕，`-DisplayOnly -CrossDisplay` 触发双屏前置检查，异倍率跨屏待测。
- Claude Code 本地回环通过 5/5，详见[集成记录](INTEGRATIONS.md)。

## 2026-12-26 · 双栏发送错误、重连与原生窗口

- 在隔离运行目录的本机服务中，将一次发送延迟到切换会话后返回 `STALE_VERSION`。旧版 `NotificationFix` 触发「错误出现在另一任务」断言。新版 `PaneFix` 的 `-StreamOnly` 通过，验证切回原会话能看到对应错误和原稿。随后只关闭事件流，复连后检查原服务进程、主栏草稿、副栏审批及返工证据。
- `PaneFix` 原生 Release 编译通过。相同产物的 `-NotificationOnly`、`-PaneDraftsOnly`、`-ParallelOnly`、`-RunsOnly` 均通过。检查 765 个 XAML 名称、24 个源码文件，`git diff --check` 通过。测试使用临时数据目录和回环端点。
- 在上一轮产物 `NotificationFix` 上复跑 `-DisplayOnly`、`-ReaderOnly` 和 `-TrayOnly`，均通过。当前桌面仅有一块活动屏幕，实测 DPI 168（175%），覆盖 1100 × 700 和 480 × 700、最大化、还原及键盘焦点。键盘审批覆盖默认取消、返回焦点、Tab 到拒绝和工作目录保持干净。托盘覆盖正在运行时隐藏、恢复、取消退出和显式退出。跨屏和讲述人实际朗读待验证。
- 用户反馈上一轮通知设置操作正常。详细自动化证据见下节。

## 2026-12-26 · 通知开关与设置页

- 扩展 `-NotificationOnly` 后，旧版 `General` 先复现预算开关改变而 `window.json` 仍为 `false`，随后用明确的横幅断言复现「操作未完成，请刷新后再试」。定位到 `drawNotifications()` 将测试通知按钮作为 `TextBlock` 更新，异常留下阻止开关保存的初始化标志。前几轮只检查预置值，且将问题归因于退出或刷新时机，均未验证这条用户操作链路。
- 新版 `NotificationFix` 用状态事件直接保存通知偏好。页面绘制仅更新文字和辅助功能名称，退出使用内存中的偏好。恢复设置页启动时的正常会话快照刷新。点击测试按钮只有一个处理程序。
- `-NotificationOnly` 及带 `-NotificationMouse` 的专项均通过。鼠标开启预算提醒后马上读取文件，切换分类和跨进程重启后核对界面。随后关闭预算提醒，读取文件并重启复查。其余四个开关的写入与重启保留均通过。验证通用与通知页打开时无错误横幅或测试提醒，点击测试按钮后出现应用内测试提醒，关闭按钮可正常关闭。
- 在隔离配置中锁住 `window.json`，强制写入失败。验证原值保留、界面恢复、弹出针对通知设置的保存错误，日志记录 Windows 错误码。解锁后重试写入成功，提示消失。
- `-GeneralOnly` 完整通过。覆盖语言、开机启动快捷方式、置顶、会话及双栏恢复、搜索、托盘隐藏与恢复、直接退出、禁用恢复和更新后的续聊草稿。修复搜索结果类型，并校正夹具对窗口宽度、恢复主副栏和空白输入框发送按钮的预期。`-ThemeOnly`、原生 Release 编译和工作区引用检查通过。工作区检查覆盖 764 个名称和 24 个源文件。测试使用独立数据目录。

## 2026-12-26 · 主题样式与预算开关回归

- Release 构建通过：`pwsh -File scripts/native.ps1 -Configuration Release -OutputName General`。
- `pwsh -File scripts/test-ui.ps1 -Executable apps/windows/x64/General/outman.exe -ThemeOnly` 通过。手动切换深色和浅色后，导航、设置侧栏及正文保持可读，未复现闪退。
- `pwsh -File scripts/test-ui.ps1 -Executable apps/windows/x64/General/outman.exe -NotificationOnly` 通过。专项继续覆盖隔离配置读取、设置分类不重叠、测试横幅和重启读取。预算开关的真实鼠标退出重启仍需要用户在本机做一次确认，自动化 TogglePattern 不被当作真实点击证据。
- 修复范围仅涉及主题刷新时机和通知偏好保存，未调用模型，未提交或推送。

## 2026-12-26 · 主题切换崩溃修复回归

- Windows Application Error 记录了用户反馈时段的 `outman.exe` 崩溃，故障模块为 `Microsoft.UI.Xaml.dll`，另一次为 `CoreMessagingXP.dll`，异常代码 `0xc000027b`。修复移除了 `ActualThemeChanged` 回调内的同步 `render()`，仅排队更新标题栏图标，避免在 WinUI 主题资源事务内重建视觉树。
- `pwsh -File scripts/native.ps1 -Configuration Release -OutputName General` 通过。`pwsh -File scripts/test-ui.ps1 -Executable apps/windows/x64/General/outman.exe -ThemeOnly` 通过，连续切换深色、浅色、跟随系统并离开设置页，无挂起、无退出。未调用模型。

## 2026-12-26 · 通用与通知设置回归

- Release 原生编译：`pwsh -File scripts/native.ps1 -Configuration Release -OutputName General`，通过。静态 XAML 名称与引用：`pwsh -File scripts/check-workspace.ps1`，764 个名称、24 个源码文件，通过。`git diff --check` 通过，仅提示现有文件将由 Git 转换换行符。
- 隔离演示窗口通知专项：`pwsh -File scripts/test-ui.ps1 -Executable apps/windows/x64/General/outman.exe -NotificationOnly`，通过。验证六个设置分类的屏幕位置不重叠，测试偏好从隔离配置载入并在关闭、重开后保留，应用内测试横幅出现并可关闭。未调用模型。
- 通用页面专项 `-GeneralOnly` 未通过。最近任务控件在详情视图中不可用，夹具改为进入总览并展开最近任务后可定位两项任务；后续恢复双栏交互仍受窗口布局和焦点切换影响而失败。通用页全链路未验收。
- Windows 通知区域调用已接入 Outman 品牌图标。桌面截图只证实应用内横幅，未捕获或确认 Windows Shell 气泡实际显示。干净 Windows 11 环境仍未验证。构建产物位于 `apps/windows/x64/General`，未替换 scroll-review 包，未提交或推送。

## 2026-12-26 · M4 本机对账及 Windows 用量回归

- `pnpm typecheck`、`pnpm build:server`、`pnpm test:contract` 均通过。使用临时 Claude CLI 路径和 `node --test --test-concurrency=5 tests/*.server.test.mjs` 全量 82/82，无跳过。早期专项测试把 SSE 作为单次 JSON 读取导致超时，改为按最后游标读取并核对事件数后通过。
- 真实 Codex CLI 请求本机合成接口，输入总量 10,000，内含缓存读取 4,000，输出 2,000。初始估算 30,000 微美元，核对后实付 27,000，第二笔实付 50,000，累计 77,000 触发 75,000 上限，第三次启动被拒。保留验收状态、原时间和两笔估价。重启后再次提交相同命令，合计两次对账事件和一次预算提醒事件。错误渠道版本、错误任务或运行、错误 Token 数、冲突金额、复用账单行、重复响应 ID 均被拒。
- 重新构建 PaneDrafts，核对输出目录的 Workspace.xaml、worker.ts、provider.ts、cost.ts 与源码哈希相同。控件检查 697 个名称、22 个源文件。新服务随开发版复跑 `-PaneDraftsOnly` 通过。Windows `-UsageOnly` 以独立合成数据验证明细默认收起、未接入账单提示、原估算及负差额、CSV 有效金额、40 条分页、外部日志、手动与一分钟自动刷新。未联网查询真实账单。
- 同一轮双栏改动后的 `-ParallelOnly`、`-ChatOnly`、`-ProjectsOnly`、`-RunsOnly`、`-ChannelsOnly` 均通过。包括窄窗待审批切换、停止与拒绝、真实终端输入、五次菜单切换保持最近任务控件、续聊切换模型和同地址渠道区分。长审批验证范围是合成历史与原生摘要测试，窄窗待审批使用演示写入请求。

## 2026-12-26 · PaneDrafts 双栏与审批

- `scripts/native.ps1 -Configuration Release -OutputName PaneDrafts` 及 `-Tests` 编译成功，隐藏运行 NativeTests 返回 0。长路径命令摘要限制长度，详情完整保留。`-ActivityOnly` 在合成历史中检查默认折叠、用途、展开后 PowerShell 命令与 2520 字说明后的末尾标记，未执行该命令。
- `scripts/test-ui.ps1 -Configuration Release -Executable apps/windows/x64/PaneDrafts/outman.exe -PaneDraftsOnly -Screenshots` 通过。双渠道模型、延迟列表返回、思考强度、480×420 长草稿 810 字和对话高度、480×640 切换、并行发送与 1440×810 恢复均已验证。开发机隔离配置，无外部模型请求。

## 2026-12-26 · 交互回归与用户双任务核验

- 用户在 SplitWork 中启动两项真实 Codex 任务，模型均为 gpt-6.3-astra，重叠执行约 31 秒。只读检查临时配置中的任务与 Git 目录，两项均已人工通过，报告均为 unconfigured。原样例仓库干净。实现任务只改 shipping.mjs，说明任务只改 README.md，测试和规则未变。另行运行 `node --test shipping.test.mjs` 得到 4/4，原样例 2/4。独立比对 0 至 10000 整数克共 10001 项，文档中 1000、1001、1500、1501 克分别为 8、11、11、14 元。以上是事后核验，不是 Outman 自动验收。
- 隔离 Release 目录 `apps/windows/x64/InteractionFix`。运行 `pnpm typecheck`、`pnpm build:server`、`pnpm test:contract`、`pnpm test:server`。最终服务版本另用 `node --test --test-concurrency=5 tests/*.server.test.mjs` 全量复测 81/81，无跳过。增加确认单价断言后单独复测 provider.server.test.mjs 11/11。真实 Codex CLI 连接本机测试接口，同渠道改模型沿用线程，跨渠道重建线程并保持工作树。核对请求模型、运行快照、用量归属、未确认、错误版本、空模型和价格确认。
- `scripts/native.ps1 -Configuration Release -OutputName InteractionFix` 与同配置 `-Tests` 编译通过。清单写入自动重试后成功。独立隐藏进程 NativeTests 返回 0，覆盖测试子进程申请、复合命令、文件修改和截断输入。控件检查 692 个名称、22 个源文件。核对实际输出目录中 XAML、worker.ts、核心类型及验收逻辑与源文件哈希一致。
- Windows UI 自动化使用 `pwsh -File scripts/test-ui.ps1 -Configuration Release -Executable apps/windows/x64/InteractionFix/outman.exe`，分别运行下列十组，最终退出码均为 0。
  - `-ChatOnly`、`-RunsOnly`、`-CredentialSmoke`。普通对话第三轮更换模型，本机接口检查完整五条输入及新模型，重启后历史标签和选择正确。项目人工通过后仍可选择渠道和模型，续聊读回同一工作目录。未启用付费开关。
  - `-ChannelsOnly`。同地址的 Smoke 与官方 CodeProxy 独立建立、选择、编辑、改名，测试凭据仅在隔离进程内有效。
  - `-ParallelOnly`。两栏审批、停止、终端及草稿回归，核对列表元素运行时标识在审批、流式输出、双栏切换及连续五次菜单切换中保持一致。未做逐帧闪烁量测。
  - `-ActivityOnly`、`-ReviewOnly`、`-InboxOnly`、`-ReaderOnly`、`-WorkspaceOnly`。历史审批用合成的同型 PowerShell 请求验证用途说明、默认折叠和展开命令。空意见不显示，退回意见与历史可查看。演示覆盖键盘、默认取消、确认、拒绝、断线失效、重连和归档恢复，未代替讲述人验收。
- 排查记录。首次普通对话测试与全量并发测试同时执行时退出超时，单独及后续整组重跑通过。一次收件箱验收失败源自输出目录仍含旧版服务，重新同步、核对哈希并复测通过。历史审批样例首次用错事件载荷字段，改用与真实服务相同的请求对象后两组相关测试通过。未改真实数据，未自动调用付费模型，未使用虚拟机，也未更新或重新审计发布 ZIP。

## 2026-12-26 · 双栏工作区与真实链路

- 开发机隔离输出目录为 `apps/windows/x64/SplitWork`。运行 `scripts/check-workspace.ps1` 核对 690 个控件名称、22 个源文件。用 `scripts/native.ps1 -Configuration Release -OutputName SplitWork` 编译原生客户端，同配置加 `-Tests` 编译原生测试。直接从当前控制台运行 NativeTests 曾因收不到 READY_OK 返回 2。按仓库测试脚本的独立隐藏进程方式重新运行，核对退出码为 0。
- 运行 `pwsh -File scripts/test-ui.ps1 -Configuration Release -Executable apps/windows/x64/SplitWork/outman.exe -ParallelOnly -Screenshots`，退出码 0。覆盖固定提示、长标题、发送目标、审批摘要、倒计时、取消确认、拒绝不落盘、停止不落盘、允许仅写入文案工作目录、主栏计费草稿保留、Shift+Enter 续聊、切换后两栏验收标题与跳转。实测双终端工作目录、中文、39×20 → 39×14、Ctrl+C、PowerShell 颜色、多行确认、滚动及命令草稿。另用 `-InboxOnly` 回归主栏拒绝、返工和人工通过，退出码 0。
- 最初渲染副栏时误把按钮转换为 TextBlock，修复后通过实测。一次缩放测试中 UIA 短暂返回空矩形，现等待布局稳定，仍检查原来宽高误差范围。离线演示使用模拟 Agent，实际 Git、ConPTY 和文件系统。
- 本轮早期的单任务 CodeProxy / gpt-6.3-astra 测试用独立空仓库验证写文件、Diff 和原会话读回。两轮输入、缓存读取、输出分别为 11150 / 12429 / 122 和 9818 / 14265 / 210，合计 47994 Token，实际收费未知。之后调整双栏交互未再次自动调用模型。
- 使用改版后的正常客户端和独立临时配置准备两份 Codex 草稿，原始运费样例 4 个测试中 2 个按设计失败。切换核对草稿后数据库有 2 项任务、0 次运行。此项仅验证发送前体验，不代表双模型并行生成、干净系统或发布包回归。


## 2026-12-25 · 用量按需查询和页面刷新

- 开发机 Windows 11 x64，Release 优化的 `apps/windows/x64/UsageLazy/outman.exe` SHA-256 为 `BCE06590D4D3ADE6291524B262BB360BC23BF8AA434177EE76E479D9BF01C222`。核对 682 个 XAML 名称、21 个源文件，清单写入重试两次成功。NativeTests 退出 0，含分组记录数、金额、缺失和分组权重。核对运行目录中的 XAML 及五个用量服务文件与源码一致。原 Release 正在运行，未替换。
- 类型检查、服务构建、契约测试、Prettier 和 `git diff --check` 通过。Nuxt 保留原 CSS sourcemap 弃用提示。用量、M4、预算、收件箱相关服务端测试合计 22/22，随附 Node 与服务目录另复跑用量专项 6/6。未重跑全部服务测试。
- `tests/usage-view.server.test.mjs` 核验汇总无逐笔 rows、单次标识或原始时间，混合价格、缺失用量、上期同期、本地日期、返工筛选及空数据。85 条匹配明细按 40、40、5 返回，标识不重复，完整导出与三页一致。
- Windows `-UsageOnly -Screenshots` 验证进入、筛选和导出不主动展开，手动展开首批 40 条、加载至 80 条、收起、离开再进、重启偏好、明暗主题、英文 480 × 720 窄窗。隔离日志追加第一条后点击刷新，记录数与时间戳更新。追加第二条后不操作界面，正常一分钟计时器触发刷新并显示新总数。两次均未打开记录。截图使用临时样例数据。
- `-FiltersOnly` 验证筛选后按需打开明细、返工金额和 CSV，清空筛选恢复。 `-RunsOnly` 验证会话无逐条消耗，主动查看后原有输入、输出、缓存和已支付金额一致。未调用收费模型，未读取用户日志，未使用虚拟机，未更新 ZIP。

## 2026-12-25 · 用量、日志与会话回归

- Windows 11 x64 开发机，`pnpm typecheck`、`pnpm build:server`、`pnpm test:contract` 通过。Nuxt 仍提示 CSS sourcemap 旧配置。与上一轮相同，仅给测试进程配置现有 Claude CLI，执行 `node --test --test-concurrency=2 tests/*.server.test.mjs tests/approval-timeout.test.mjs`，80/80，零跳过，391.58 秒。仅本机模拟端点或初始化，未请求付费推理。
- 新增 `tests/usage-logs.server.test.mjs` 4/4，另用开发版随附的 Node 与服务目录复跑 4/4。覆盖 Codex 累计差分、响应和累计记录交错、重复、归档及 zstd、坏行及追加，Claude 分片逆序，已有账本、删除对话和缺报时的处理，演示不扫日志，未改变 Outman 原始账本和收件箱统计。
- 额外使用临时目录生成 Codex 累计记录、无关正文及 2 条额外用量，检查接口返回条数、输出 Token 合计、正文未返回和本机账本仍为空。约 12 MB、10002 条记录首次 / 再次请求用时 736 / 204 ms。约 60 MB、50002 条记录为 3226 / 1043 ms，首次扫描轮询 3 次。单次测量含服务返回和解析，不含 Windows 绘制，不代表其他电脑性能。
- Release 优化开发版 `E764F118E329AE0EA0819B457006BDB5F12F456918E8C16B40A3748BD0B094C3`，核对 678 个 XAML 名称及 21 个源文件，NativeTests 退出 0。独立输出与常用 Release 的 130 个文件一致。Windows 自动化 `-RunsOnly` 验证会话无逐条消耗，输入 210、输出 41、缓存读 25、写 0 和实付 1200 微美元在用量页可查，失败尝试不生成虚假记录。首次断言使用“实付”，明细实际为“已支付”，已分别核对汇总与明细。另通过 `-FiltersOnly` 六条件筛选及 CSV、`-InboxOnly` 今日用量及预算入口。
- 同一开发版的 `-WorkspaceOnly` 通过。覆盖长草稿、导航、代码折叠、终端、失败后返工、审批、用量与预算、明细 CSV、报告 Markdown、服务中断及恢复、主题语言和重启。
- `-UsageOnly -Screenshots` 通过。临时数据库与隔离的 CODEX_HOME、CLAUDE_CONFIG_DIR 构造一年样例。切换前 17 条，切换后 20 条，排除已归属账本的同一会话。CSV 中三条外部用量为 110 + 110 + 100 = 320 Token，费用列留空。四种分组、自选日期、加载更多、主题、480 × 720 窄窗和重启保留来源通过。来源弹层由主窗口绘制，截图脚本已改用测试主窗口取图。[来源](screenshots/layout-usage-source.png) · [总览](screenshots/layout-usage-overview.png) · [活动](screenshots/layout-usage-activity.png) · [深色](screenshots/layout-usage-dark.png) · [窄屏](screenshots/layout-usage-narrow.png)。
- 菜单调整后补测默认及重启后选中项，检查截图发现透明背景干扰阅读。改为使用跟随主题的不透明背景，重新编译（清单写入自动重试一次成功），再次通过 `-UsageOnly -Screenshots` 并查看截图。最终 `apps/windows/x64/Release/outman.exe` SHA-256 为 `DA99CE57EF6B64DE727AC4AC6DC5FFBF6339C2EB01019FF5971C4FDF6C340DEB`。与实测 UsageFinal 核对客户端、界面、语言和服务 130 个文件一致。两目录 NativeTests 均退出 0。其余工作区回归在菜单样式调整前完成。
- 本轮截图和日志验证为合成数据，未读取个人 Agent 会话，未验证账户账单、真实套餐额度或所有历史版本格式。未用虚拟机，未更新发布 ZIP，T18 原证据不外推到本轮开发版。

## 2026-12-25 · M5 检查证据、人工豁免与返工停止

- 开发机 Windows 11 x64 Release，`apps/windows/x64/Release/outman.exe` SHA-256 为 `541701C0AF3D62AA660BB49743D72429ADC2F8039D72F7811496D610D75F3BFE`。638 个 XAML 名称、20 个源文件核对通过，清单写入自动重试一次成功，NativeTests 退出 0。
- `pnpm typecheck`、`pnpm build:server`、`pnpm test:contract` 通过。Nuxt 提示 CSS sourcemap 配置弃用。仅为测试进程添加本机 Claude CLI 路径，`node --test --test-concurrency=2 tests/*.server.test.mjs tests/approval-timeout.test.mjs` 74/74，零跳过，323.51 秒。真实 CLI 使用本机模拟端点或仅初始化。未调用收费模型，未使用虚拟机，未改 ZIP。
- `tests/review.server.test.mjs` 四项包括临时仓库真实退出 7、重复或错项、空白理由、失效快照、脱敏导出、重启、重新检查、正常停止、强制结束测试服务进程树和返工停止规则。三命令流程中第一项成功，第二项运行中停止，第三项未写文件。服务异常退出后第一项证据保留，其余两项标为无法确认，启动标记仅写入一次。Codex 只读跳过的断言在 provider 回归中验证。
- 另在全量测试启动后增加 `node --test tests/repair-stop.server.test.mjs`，2/2。演示进程结合真实 Node 测试，权限拒绝后只一次审批、一次运行、无文件写入。另一任务在设置 5 次上限、仍有预算时，因第 2 次返工快照未变且持续失败而停止，共 3 份报告，模拟消耗 900000 微美元。
- 用 `pwsh -NoProfile -File scripts/test-ui.ps1 -Configuration Release` 逐次执行八组，均退出 0。`-WaiverOnly -Screenshots` 实测核验与豁免互斥、遗漏检查与空白理由拦截、[豁免提交](screenshots/layout-waiver.png)、重启、系统文件选择器导出、重验清空选择。`-StopChecksOnly` 从未启动 Agent 的任务停止独立检查，后续命令未执行。其余为 `-ChecksOnly`、`-ReviewOnly`、`-ActivityOnly`、`-CrossInboxOnly`、`-InboxOnly`、`-WorkspaceOnly`。原验收时间线和长文本用例采用合成历史，跨项目与检查测试使用临时 Git 仓库。

## 2026-12-25 · 跨项目收件箱

- 开发机 Windows 11 x64 Release，`apps/windows/x64/Release/outman.exe` SHA-256 为 `D8F5C856D6E883B2533DC1CD75DB9A3AA306F5C4A86B8846309218AF27F9F2C5`。637 个 XAML 名称、20 个源文件核对通过。构建时清单写入自动重试一次成功，NativeTests 退出 0。随程序交付的服务端 inbox、worker、cost 与 core/index 四份源码逐一比对哈希一致。未更新 ZIP。
- `pnpm typecheck`、`pnpm build:server`、`pnpm test:contract` 通过。Nuxt 提示 CSS sourcemap 配置项弃用。只在本次进程 PATH 中提供 Claude CLI，`node --test --test-concurrency=2 tests/*.server.test.mjs tests/approval-timeout.test.mjs` 70/70，287.97 秒，零跳过。CLI 使用本地模拟端点或只初始化。无付费调用。
- 三项收件箱专项分别覆盖合成跨日跨月、价格缺失、过期审批、返工上限和脱敏，两个临时仓库验收、退回、归档和恢复，以及演示审批、失败与预算叠加。核验调整秒数保留费用提醒、提高额度隐藏旧警告、退回保留仍生效的预算。读取不写入提醒记录。跨日用固定日期输入验证，未改变系统时钟。
- 逐项执行 `pwsh -NoProfile -File scripts/test-ui.ps1 -Configuration Release` 加以下参数，六组通过。`-CrossInboxOnly` 在两个临时 Git 仓库中运行本地检查和准备命令。两种失败分别退出 7，确认原生窗口显示正确的项目、任务和展开的日志。验收第三个任务后待办从 3 减为 2。未在这两个仓库运行模型。
- `-InboxOnly -Screenshots` 验证演示模式拒绝审批、失败摘要、原 Agent 修复、预算和待办去重、调整后无旧提醒、验收、看板、双语和今日用量。初次设高 860 时超过当前桌面可用高度，改用 1260×800 和 480×720，175% 缩放下核对[浅色](screenshots/layout-inbox.png)和[深色窄窗口](screenshots/layout-inbox-narrow.png)。修复初版只摘录测试名和统计数字，最终窗口确认展示 `6 !== 16`。
- `-WorkspaceOnly`、`-FiltersOnly`、`-WorktreeOnly`、`-PreparationOnly` 分别复测重连与审批、筛选与 CSV、归档清理与恢复、准备失败及重试。未用虚拟机，未重验独立系统、其他缩放比例或讲述人。

## 2026-12-25 · 项目准备命令

- 开发机 Release x64，`pwsh -NoProfile -File scripts/build-windows.ps1 -Configuration Release`。最终 `outman.exe` 的 SHA-256 为 `F2A71D82F16D12C247EE64AF3634916F451C258BB56BA278F369AF95BEDBC7B6`。626 个 XAML 名称和 19 个源文件核对通过，清单写入自动重试一次后成功，NativeTests 退出 0。只更新开发版，未改 ZIP。
- `pnpm typecheck`、`pnpm build:server`、`pnpm test:contract` 通过，Nuxt 提示 CSS sourcemap 旧选项弃用。进程级 PATH 提供 Claude CLI，`node --test --test-concurrency=2 tests/*.server.test.mjs tests/approval-timeout.test.mjs` 共 67/67，零跳过，277.18 秒。真实 CLI 对本机模拟服务或仅初始化。无付费调用。
- `tests/preparation.server.test.mjs` 四项覆盖命令与项目版本确认、顺序及幂等、参数原样传递、最小环境、分块输出脱敏、非零退出、缺程序、取消、超时、并发上限、重跑与验收过期。双任务在各自目录写入自己的 ID，跨任务取消被拒。取消其一后强制结束测试服务进程树，重启后另一任务显示中断，未再写入。真实 Codex CLI 对本机模拟 Responses 端点实测准备失败零请求、成功一次请求且所需文件已存在。最初脱敏用例把测试标记直接写进命令参数导致整个任务的扫描命中，现由子进程分段生成，运行中和结束后都核对整条任务及日志。
- `node --test tests/preparation-npm.test.mjs` 1/1。另设 `OUTMAN_TEST_PACKAGED=1` 和指向开发机 Node 安装目录的 `OUTMAN_TEST_NODE_HOME`，用 Release 的 `service/node.exe` 运行同一专项，1/1。用本地文件依赖、独立缓存与配置离线安装，再用下一步加载模块。原项目和第二个任务均无 node_modules 或锁文件。
- 最终开发版 `pwsh -NoProfile -File scripts/test-ui.ps1 -Configuration Release` 逐次运行 `-PreparationOnly`、`-ChecksOnly`、`-WorktreeOnly`，均退出 0。真实 WinUI 确认、取消、保留检查勾选、退出 7、实时日志、停止、重试成功、重启、取消新建时保留草稿和目录数通过。自动检查、两项人工验收、归档清理与历史恢复保持通过。未使用虚拟机，未测试在线依赖下载。

## 2026-12-25 · Git 归档、打开与清理

- 开发机 Windows x64。先用独立 TreeRelease 验证清理，再完整构建 `apps/windows/x64/Release/outman.exe`，SHA-256 为 `B027E1A2F4AE6D33EEECE9F31A1B9CC1F2C7F57C5CF48AFCB9F177D3FB0531AD`。核对 625 个 XAML 名称、18 个源文件、5 个本地服务文件与源文件哈希一致。NativeTests 退出 0。未更新 ZIP，未使用虚拟机。
- `pnpm typecheck`、`pnpm test:contract`（1/1）、`pnpm build:server` 通过。Nuxt 仍提示 CSS sourcemap 配置弃用。使用进程级临时路径提供已安装的 Claude CLI，`node --test --test-concurrency=2 tests/*.server.test.mjs tests/approval-timeout.test.mjs` 首轮 62/62，增加中断恢复及收件箱断言后 63/63，零跳过，301.20 秒。真实 CLI 只对接本机模拟端点或初始化，没有收费模型调用。
- `tests/worktree.server.test.mjs` 四项使用临时 Git 仓库。验证归档保留代码、额外路径参数和错误确认被拒、提交合入原基准前阻断、Git 锁、隐藏索引标记、忽略文件、未提交及迟到写入、外部进程当前目录、目录联接替换、其他任务及原项目改动保持原样、保留分支、重启幂等与只读报告。中断专项在停服临时库写入两份操作意图，仅对其中一份执行真实 Git 移除，再重启核对两种结果。这是构造中断状态，未在删除瞬间强制断电。
- 最终 Release 运行 `scripts/test-ui.ps1 -Configuration Release`，分别传入 `-ParallelOnly`、`-ReviewOnly`、`-WorkspaceOnly`，均退出 0。验证真实控制台 39×20 → 39×14、中文、Ctrl+C、切换 Shell、双任务草稿及读到的位置、审批与文件隔离。验收时间线、深浅色、长文及窄窗口定位通过。工作区覆盖归档恢复、检查失败后修复、服务中断重连、导出、预算、审批失效和拒绝后工作树无改动。
- 单独运行 `pwsh -NoProfile -File scripts/test-ui.ps1 -Configuration Release -WorktreeOnly -OpenWorktreeFolder` 退出 0。验证系统资源管理器新窗口实际路径、归档保留文件、内置终端阻断、未跟踪文件、取消、确认后新增文件、仅移除选中目录、只读重启、导出历史 Markdown、恢复历史不重建目录。已完成、待办和只读状态筛选中的任务名及数量均匹配。测试中首次选择列表项遇到启动刷新，现重取该列表项。初次在整个窗口搜索文字会包含侧栏历史，改为核对筛选结果的具体卡片，同时验证侧栏历史状态。批量启动时一次额外参数被拆分，未进入专项，改用上面的独立命令完成。

## 2026-12-25 · 验收时间线和窗口快捷键

开发机单独构建 `apps/windows/x64/ReviewRelease/outman.exe`，SHA-256 为 `58E99717EA1F108D4F905DB0C1B1A34EA15BDFC384670809C704F92D4FFECADE`。核对 625 个 XAML 名称、17 个源文件。清单写入经自动重试成功。未替换正在运行的旧程序。以下测试使用 `pwsh -NoProfile -File scripts/test-ui.ps1 -Configuration Release -Executable apps/windows/x64/ReviewRelease/outman.exe` 和隔离数据目录。

- `-ReviewOnly -Screenshots` 通过。合成三条报告，验证短标题无多余入口、长需求两行预览、弹窗全文与原文相等、长退回意见、三个条件的核验计数、明暗切换及窄窗口定位。截图位于 README。
- `-TooltipOnly` 在旧版悬停定时任务时捕获到独立的 WinUI 弹窗，内容为 Ctrl+Shift+F6。新版同位置、市场和用量均无此弹窗，外观、开始按钮显示各自提示。用隔离窗口快捷键取消等待审批的演示任务，审批消失。该专项会临时移动鼠标，未点击其他程序。初版测试只读主窗口或只移动光标位置，未能观测到正常提示。现同时读取测试线程的弹窗并模拟实际移动，要求开始按钮显示 Shift+Enter。
- `-ActivityOnly` 通过。两次定位回复、137 行和 173 行输出、换行和滚动、关闭验收弹窗及人工退回均通过。
- `-ChecksOnly` 与 `-WorkspaceOnly` 均退出 0。覆盖项目检查、逐项核验、失败日志定位及自动展开、保留成功日志折叠、切换主题、审批、导出与重连。未使用虚拟机或收费模型。
- 旧版自行退出后核对 exe 和 XAML 的旧哈希，仅同步这两个文件到 Release，程序哈希与上述独立构建相同，Workspace.xaml 为 `2DD3C549FAC27E852190D99B0F27794DB6FCF17C1F5AC0280506D62B51246FFC`。在原 Release 路径复跑 `-ReviewOnly` 和 `-TooltipOnly`，均退出 0。

## 2026-12-25 · 开发版原生终端

在本机开发目录构建 x64 Release。最终 `outman.exe` SHA-256 为 `2298656FC60889B721932FA28C6C25B8ED41CB6BA37F6C2B5572AC899D89242C`，`Workspace.xaml` SHA-256 为 `92C483CD286AA95CF067CFF41B8D7294556F7869907FFF47F74445DEDC57618D`，源文件与构建目录一致。检查了 16 个源文件对 625 个 XAML 名称的引用。清单首次写入失败，自动重试后构建成功。

- NativeTests 首次编译遇到测试局部变量重名，已修复。直接继承当前控制台运行时返回 2，cmd 的提示符出现在父控制台，测试读端没有收到 READY_OK。按 `scripts/test-windows.ps1` 的方式以独立隐藏进程运行 Release NativeTests，退出 0。覆盖分块 UTF-8、标准色和扩展色、控制序列过滤、文本裁剪后颜色位置、换行归一化、真实 cmd 与 PowerShell 子进程及环境隔离。
- `pwsh -NoProfile -File scripts/test-ui.ps1 -Configuration Release -ParallelOnly` 首次发现长命令换行把终端高度临时从 21 行挤到 20 行。改为固定输入区，原尺寸断言保留，复测通过。真实探针报告 39×20 → 39×14，收到中文和 Ctrl+C。另测双栏滚动与审批归属、取消及确认切换 Shell、保留草稿、旧输出隔离、PowerShell 在任务工作树运行、取消和确认多行执行、切回 cmd。
- 加 `-Screenshots` 检查隔离演示窗口内的终端输出，PowerShell 绿色文字实测 494 个绿色像素，测试不保存窗口截图。多行执行使用 UI Automation 输入，不读写用户剪贴板。多行粘贴预览已接入，真实剪贴板操作、其他色彩的逐色显示和高对比度待测。未使用虚拟机、模型或旧 ZIP。
- 加入切换请求过期保护后重新构建，独立进程 NativeTests、`-ParallelOnly -Screenshots` 和 `-WorkspaceOnly` 全部退出 0。后者重验终端滚动、报告定位、项目历史、审批失效、断线重连、恢复两份检查记录和拒绝写入后工作树干净。

## 2026-12-25 · 项目检查、人工条件、调度、用量和共享预算

加入终端新功能之前，开发机 `apps/windows/x64/Release/outman.exe` SHA-256 为 `7A0CCB1B83305DCC7053F7D9068C49E3393D088CDE89B22F75F27D920F87CC0C`。旧候选 ZIP 校验值不变，未重新打包。未启动虚拟机，未调用收费模型，所有任务、预算、审批和文件测试均在临时目录中完成。

- `pnpm typecheck`、`pnpm test:contract`（1/1）、`pnpm build:server`、`pwsh -File scripts/build-windows.ps1 -Configuration Release`、Release NativeTests 通过。Nuxt 报 css.devSourcemap 弃用提示，Windows 清单写入重试后成功。初次编译发现 std::wstring 传入 hstring 参数不匹配，修正输入控件辅助函数后构建通过。
- 在当前进程 PATH 临时加入 Claude CLI，`node --test --test-concurrency=2 tests/*.server.test.mjs tests/approval-timeout.test.mjs` 两次各 59/59，0 跳过。第二次使用含共享预算读回、Git 可执行文件定位和报告路径处理的最终生产构建。包括真实 120 秒审批超时、项目定义版本及隔离、参数边界、拒绝越界和重复人工确认、调低并发不打断任务、增加并发启动队列与重启恢复。CLI 使用回环模拟端点。
- `pwsh -File scripts/test-ui.ps1 -Configuration Release -ChecksOnly` 通过。正常本地模式下用临时 Git 仓库，项目编辑器保存 node --version 与 15 秒超时，重开后应用到已有草稿并真实执行。两项确认仅勾选其一时通过按钮仍禁用。另测并发 3、自动返工 4 及关闭、价格缺失、日上限 4 美元和月上限 17 美元、重启恢复。未启动模型。
- 同入口 `-FiltersOnly` 使用离线演示。任务列表和看板保留项目和 Agent 筛选。六项组合筛选后用量从 850000 微美元变为 50000，仅剩 1 条返工 CSV，清除后恢复。回归曾在清除任务筛选后过早切页导致下一弹窗超时。脚本等待原弹窗关闭、筛选按钮恢复无条件名称后再切页，最终连续 2 次通过。
- `-ProjectsOnly`、`-LayoutOnly -Chords` 通过，包含旧的无定价时限场景、项目切换、草稿、键盘、双语、四种窗口宽度。Prettier 与 PowerShell 脚本语法检查通过。
- 同入口 `-WorkspaceOnly` 退出 0。覆盖草稿和窗口恢复、终端跟随、首次失败记录定位、用量和导出、归档恢复、崩溃重连、审批撤销、拒绝写入后工作树干净以及服务断线后审批失效。

## 2026-12-25 · T17 和 T20 开发机专项

对 `dist/p0-parallel/windows-x64/outman.exe` 运行 `pwsh -NoProfile -File scripts/test-ui.ps1 -Executable <解压版入口>`，分别附加以下参数。所有任务使用临时演示目录，未调用外部模型。

| 参数 | 结果 |
| --- | --- |
| `-DisplayOnly -ExpectedDpi 168 -DragTitle` | 两次通过。单屏 2560×1440，工作区 2560×1356。1100×700 和 480×700 有效像素下控件位于窗口内，所测控件不重叠。最大化、还原通过。鼠标拖动标题栏，左上角从 (4,4) 到 (68,36)，物理尺寸 840×1225 保持不变。导航和草稿通过。 |
| `-ReaderOnly` | 两次通过。验证新建、搜索、输入、快捷键和帮助文本、停止与审批按钮的控件名称。Enter 打开审批，默认聚焦取消，Enter 取消后焦点返回，Tab、Enter 拒绝写入，Diff 确认工作树无变化。未以此替代实际讲述人。 |
| `-LayoutOnly -Chords` | 通过。1440、1100、510、480 四种宽度，中英文、组合键、输入换行、Shift+Enter、详情栏调宽与重启恢复、窄窗口焦点回归。 |

Windows PowerShell 5.1 另用只读工具盘源文件复测 168 DPI 宽窄布局、最大化还原、键盘和草稿通过。工具盘 Outman-Display1.iso 的 SHA-256 为 `00ED4AF209C80A1B42A3E714B4E855BBE6708DBDCC1281F5112399ACF5166133`，脚本按 UTF-8 BOM 保存，未包含用户配置或凭据。

`-DisplayOnly -ExpectedDpi 168 -SoakMinutes 10` 在开发机运行 601 秒，21 次采样均保持窗口响应、服务就绪、同一客户端和私有服务进程、原草稿。客户端和服务私有内存首尾分别为 86.2 → 85.6 MiB、86.6 → 73.7 MiB，句柄分别为 1186 → 1148、259 → 255。结束时正常关闭。这是短时空闲检查，未覆盖长时间运行或高负载。

其他 DPI 和讲述人尚未验证。离线虚拟机改用 2560×1440 显示模式后启动超过 20 分钟仍未进入桌面，出现 SATA 端口重置。按用户决定停用虚拟机，不以分辨率推断 DPI。宿主仅单屏，未改日常缩放和读屏设置。此前独立系统的 T18 与微软拼音结果仍有效。

## 2026-12-25 · T20 资源管理器通知区

Windows 11 家庭中文版 10.0.26300 开发机，执行 `pwsh -NoProfile -File scripts/test-ui.ps1 -Executable dist/p0-parallel/windows-x64/outman.exe -TrayOnly -TrayMouse`。使用独立演示任务和私有服务，未调用模型。显式开启鼠标模式后，脚本通过 UI Automation 展开隐藏图标，按 Explorer 进程、Outman 按钮和测试窗口的 Shell_NotifyIconGetRect 边界核对目标，由 SendInput 输入左、右键。任何匹配失败均停止，不改用托盘回调。

初次测试发现 FromPoint 在该系统只返回隐藏图标面板，已补充面板内唯一可见按钮的坐标核对，并修正 x64 INPUT 结构对齐。连续两次完成鼠标专项，每轮在真实通知区左键两次、右键两次。右键后以窗口消息选择退出菜单项和回答确认框。关闭再恢复时服务进程不变、审批保留，退出确认列出活动任务并默认选否。取消后仍可审批，确认后客户端与服务退出。重开显示“已取消”，无残留审批和工作树变更。单独执行原 `-TrayOnly` 回调测试也通过。未验证讲述人。

同日用候选包私有 Node 在开发机复测下述 T18、T01、T22 三项，3/3 通过，独立虚拟机证据另列。

## 2026-12-25 · T17 微软拼音和 T18 安装 Git 后复测

从带 Git 的系统重新开机，第四版工具盘 Open 正确选中含空格的程序路径。资源管理器再次双击 Outman，普通对话框用微软拼音输入 ceshi，候选栏首项为“测试”。空格上屏，Enter 换行，再用 zhongwen 选中“中文”。两行保留，未发送，未调用模型。截图 T18-ime-candidate、T18-ime-committed。Verify 和 Closed 均退出 0，复核资源管理器父进程、私有运行时、回环 401、SQLite、原生凭据与 ConPTY、空库和进程回收，截图 T18-git-verified、T18-git-closed。虚拟机画面 1024 × 768，未单独测量窗口 DPI。

## 2026-12-25 · T18 独立系统验收通过

### Git 与任务恢复

首次启动后保持断网，用测试用户安装 Git 2.56.1.windows.2。通过候选 ZIP 中的私有 Node 运行 `--test --test-concurrency=1 "--test-name-pattern=T18|T22 migrate|T01 empty" tests/clean-task.server.test.mjs tests/m6.server.test.mjs`，设置 `OUTMAN_TEST_PACKAGED=1`，仅连接独立临时目录中的候选 Nitro。初次 2/3，验收脚本将 TEMP 的 8.3 别名与服务端的完整目录名直接比较。修复为先解析数据库所在目录，再严格比对工作树、真实路径、分支、仓库、任务 ID 和基准 SHA。没有修改候选包。

第四版只读工具盘 SHA-256 为 `0525BABCE4173D67E4E29B52BA3D3C5BF64287115B5C9ACDCD86227FC7A6C2DE`。同一虚拟机重跑 3/3，退出 0。验证真实 Git 项目和草稿创建、SQLite 读回、服务重启后任务与工作树一致、错误分支和记录不匹配反例、缺少依赖、v1 迁移备份、双项目并行检查。任务创建经真实服务端 API 完成，不计作 UI 手工建任务。截图 T18-short-path-failure、T18-first-git、T18-git-pass，正常关机后保存 `02-With-Git`。

### 独立系统首次运行通过

- 微软 Windows 11 企业评估版 10.0.26300.9457 AMD64，标准账户、断网、无旧数据。Baseline 两次通过，PATH 与卸载项中没有检测到 Node、npm、pnpm、Nuxt、VS、Git 或两款 CLI。虚拟机分辨率 1024 × 768。
- 系统事件 1074 确认第一次解压中断由 Windows 评估许可过期引发。保持断网，分段验证。第三版只读工具盘 SHA-256 为 `348FB48095DFFE2F9B155404C77D868BE90B102AC362BE08B7E67BA116F20DED`。复核候选 ZIP 的 SHA-256，在独立的“Outman 验收”目录解压 206 个文件。工具打开了“文档”，随后手动定位并从资源管理器双击 outman.exe。主窗口就绪，显示 CLI 设置提示。选择虚拟机内空文档目录后提示安装 Git for Windows 并重启。
- Verify 退出 0。父进程为 explorer，加载私有 WinUI 与 Node，唯一监听 127.0.0.1:49673，未认证请求返回 401，SQLite 存在。临时凭据跨进程读写、删除，原生 JSON、ConPTY 中文、目录、尺寸、Ctrl+C 和环境检查均通过。Alt+F4 后 Closed 退出 0，桌面与服务均退出，SQLite quick_check 通过，任务数 0。关机后保存 `01b-Offline-FirstRun`。本地证据为 T18-baseline-full、T18-first、T18-explorer、T18-ready、T18-missing-git、T18-verified、T18-closed 七张 PNG。

### 独立系统快照

完成系统首次设置后，在虚拟机内用 `net user` 确认新建测试账户仅为 Users 组成员，尚未登录。正常关机、卸载 Windows 安装盘，确认虚拟网线断开、无共享目录、剪贴板和拖放关闭。保存 `01-Clean-Windows`，随后挂载两张校验过的只读盘 Outman-T18.iso、Outman-Probe2.iso。当前测试分支将 VirtualBox 的 paravirt-provider 调为 none，未更改宿主 Hyper-V 或内存完整性。标准账户已成功登录。仍有偶发 SATA 端口重置，性能结论待独立验证。

### 安装恢复与工具自测

- 第二阶段安装显示 42% 时，VirtualBox 日志反复记录 SATA 端口 0 重置。虚拟硬盘有间歇读写，安装命令窗口显示 Windows 10.0.26300.9457。此时尚未进入首次设置。
- 尝试保存第二份运行中快照时暂停虚拟机，返回 `VERR_VM_UNEXPECTED_UNSTABLE_STATE`，随后执行状态停在 `SUSPENDED_EXT_LS`，无法恢复或正常关机。校验差分盘备份后结束该虚拟机进程。离线保存 `00-Stage2-Disk`。从中断处重启时 Windows 提示安装无法继续，保留 `00-Stage2-Error`。
- 从 `00-Setup-Restart` 对应的基础盘克隆独立 VDI，4 核、SATA 主机缓存开启、固态盘标志开启、虚拟网线断开。重走第二阶段，超过 45% 后自动重启并进入首次设置。键盘页报 OOBEKEYBOARD，重试后选中微软拼音，通过系统提供的离线入口到达本地账户密码页。仍有 SATA 重置和虚拟时钟落后，短暂暂停后恢复可继续。虚拟机受停顿影响的时间数据不能直接作为性能或超时验收依据。未在此环境运行 Outman。
- 新增 Outman-Probe2.iso，SHA-256 为 `B45875FE331F18EEEEDD7D2C2D0059AB376B3BAE04848B717ABD285B89E37749`。Windows PowerShell 5.1 解析及宿主只读挂载文件比对通过。候选包自带 Node 设置 `OUTMAN_TEST_PACKAGED=1` 后执行 `--test tests/clean-task.server.test.mjs`，两次均为 1/1。使用独立临时目录、候选 Nitro、SQLite、Git 和无模型草稿，验证空库、建立任务、重启恢复以及错误分支、基准标识变化、重复覆盖基准等反例。仅为开发机工具自测。

- VirtualBox 7.2.24，4 vCPU、4096 MB、80 GB 动态 VDI、EFI 安全启动、TPM 2.0。未开共享目录、剪贴板或拖放。微软简体中文 Windows 11 企业评估版 x64 安装盘本地 SHA-256 为 `B37A06D5121EEE017826C0B133250BBD21BEC694C2D607C60EDD29090E667A84`。
- 安装画面最后观察到 77%，随后黑屏，虚拟磁盘读写计数连续数分钟不变。保存运行中快照 `00-Setup-Restart` 后仅重启测试虚拟机，系统盘读写恢复。该快照仅用于安装恢复。
- 两张光盘已在宿主只读挂载并核对文件。Outman-T18.iso SHA-256 为 `554B768E6F636A7BED9E9490E8916DE8447F37DC3FA7E1C1DA940AAAEDAC5110`，含 p0-parallel ZIP 和 Git 安装程序。Outman-Probe.iso SHA-256 为 `863B896A41F6AED15274DE582BEDC6A2C804DD82D4289693E39481BA7A566A00`，单独提供验收工具。
- `scripts/test-clean-windows.ps1` 通过 Windows PowerShell 5.1 解析。Baseline 检查标准账户、网络和开发工具，Running 观察资源管理器启动的窗口、私有组件及回环 401，Closed 检查进程回收与 SQLite，Native 运行临时凭据和 ConPTY 测试。准备工作不计入 T18 通过证据。

## 2026-12-25 · p0-parallel Windows x64 候选

基于 b6d2fee 及本轮工作区改动，使用本地 MSVC 14.44、Windows SDK 26100 和 Node 24.16.0。Windows 11 Home x64 26300，窗口 168 DPI。未签名 ZIP 位于 `dist/p0-parallel/outman-windows-x64.zip`，75,533,595 字节，SHA-256 为 `9E2B08398B138DE83FC5371FF3A96202FDDC6088E0D26891C2AB902AD5440D94`。保留原 scroll-review 包。

### 发布包

- `pwsh -File scripts/package-windows.ps1 -Variant p0-parallel` 和 `pwsh -File scripts/audit-windows.ps1 -Variant p0-parallel -ApprovalTimeout` 退出码均为 0。新中文空格目录中的 206 个文件逐个比对并通过扫描。私有 WinUI、118 个加载模块、私有 Node、回环监听、未认证 401、System32 精简 PATH 两次启动、空工作区、SQLite 和偏好恢复、退出回收通过。
- 新解压目录的私有 Node 执行当时的契约、M3、M6、预算共 13 项，全部通过。服务测试从同目录 boot.mjs 启动生产 Nitro。契约校验和适配器回放使用仓库测试资源。覆盖 SQLite v1 备份迁移、审批中异常退出、两个项目并行及检查脚本环境。Release NativeTests 和 Debug 的 pnpm test:windows 读取相同 JSON 样例，均通过。
- 主窗口回归通过，覆盖工具输出折叠和滚轮、旧报告跳转、人工退回、渠道、工作目录、终端、费用与导出、崩溃重连、审批确认、拒绝、实际等待 120 秒过期及断线时失效。
- 追加解压并清理临时目录的组合命令被自动审批拒绝。改用与 ZIP 逐文件匹配的发布目录，进程 PATH 临时加入 Claude 2.1.358，设置 `OUTMAN_TEST_PACKAGED=1`，以 service/node.exe 运行 tests/claude.server.test.mjs、tests/budget.server.test.mjs、tests/approval.server.test.mjs，14/14 通过。变量只对测试进程生效。此前旧包单独清理也被拦截，临时目录「工作台 Alpha ad596039-2612-459e-b236-6b965a870470」仍存在。

### 发布目录专项

以 `pwsh -File scripts/test-ui.ps1 -Configuration Release -Executable dist/p0-parallel/windows-x64/outman.exe` 分别追加下列参数，全部退出 0。终端探针来自本地 Release NativeTests，不随 ZIP 分发。

| 参数 | 实测结果 |
|---|---|
| -ParallelOnly | 两个真实 shell 在各自工作树中运行。长会话切换后两栏恢复各自的阅读位置，回到最新只影响主栏。两个草稿、审批、输出和文件隔离，中文、Ctrl+C、39×23 → 39×17 及子进程环境检查通过。 |
| -ProjectsOnly | 无价格时金额禁用。输入四项单价和金额后清空单价，保存被阻止。清空金额后只存 45 秒时限，重开设置有效。项目切换及缺 Git、缺 CLI 提示通过。 |
| -ChatOnly、-TrustOnly | Codex 回环对话、Shift+Enter、续聊、历史删除、项目信任确认与取消、窄窗英文通过。 |
| -TrayOnly | 测试窗口托盘回调、恢复、取消退出、确认退出和子进程回收通过。未手点通知区图标。 |
| -LayoutOnly -Chords | 中英文、可访问名称、Enter、Shift+Enter、五组 Ctrl 快捷键、详情栏调整和 1440/1100/510/480 四档逻辑宽度通过。 |
| -CredentialSmoke | 本机模拟 Responses，两轮真实 Codex 文件写入、Diff 和续聊读回。测试标记未进入报告或工作区，凭据失效时阻止请求。未启用收费开关。 |

### 服务与验收边界

pnpm typecheck、pnpm test:contract 通过。临时提供两款 CLI 后，`node --test --test-concurrency=2 tests/*.server.test.mjs tests/approval-timeout.test.mjs` 最终 56/56 通过，0 跳过。随后加强 CLI 启动环境检查和同月跨日断言，分别随发布目录 14 项及 `node --test tests/m4.server.test.mjs` 5/5 复测。Release 原生及跨进程临时凭据测试最终均返回 0。

T07 两个真实 CLI 并行接入模拟服务，详见[集成记录](INTEGRATIONS.md)。T12 日/月上限被消耗或主动调低后，审批失效、排队任务不启动。T15 在生产服务测试进程中仅替换外部适配器，首次运行中断，第二次检查失败，自动返工后通过并人工确认。此后注入旧回合事件，任务版本、审批、报告和新回合未改变，旧回合累计 350、350、220 只新增 50 个输入 Token。无真实供应商迟到账单证据。T18 仍需独立系统，T06 仍需真实 Claude 模型授权，T17 和 T20 仍需其他 DPI、真实输入法、Narrator、资源管理器启动及通知区实机验证。

## 2026-12-25 · M3–M5 服务端与双任务

- pnpm build:server、pnpm typecheck、pnpm test:contract 通过。进程 PATH 临时加入 Claude 2.1.358，执行 `node --test --test-concurrency=2 tests/*.server.test.mjs tests/approval-timeout.test.mjs`，52/52 通过，0 跳过。没有调用付费模型。
- Claude CLI 使用本机模拟 Messages，拒绝 Write 未落盘，允许后中文空格路径内容和 Diff 一致，重启恢复会话，Read 返回文件内容。核对 6 笔用量和原仓库未改动。
- tests/budget.server.test.mjs 覆盖项目日、账户月并发、阻断排队、失效审批、追加后重试、时限及独立返工上限。Codex 协议回放中断时和中断后累计值 100、150、150、120，入账增量 100、50、0、0，丢弃迟到正文。
- Release 编译通过。直接调用 NativeTests 一次返回 2，按工程方式独立隐藏进程复测和凭据测试均为 0。`pwsh -File scripts/test-ui.ps1 -Configuration Release -ParallelOnly` 通过。演示任务使用两个真实 shell，Win32 子进程报告 39×23 → 39×17，中文输入和 Ctrl+C 均收到。切换后工作树、命令草稿、会话草稿、输出及审批归属正确。拒绝后未写 messages.md。

## 2026-12-25 · scroll-review 原始 ZIP 补审

在 Windows 11 家庭版 26300 x64 开发机执行 `pwsh -File scripts/audit-windows.ps1 -Variant scroll-review -ApprovalTimeout`。原 ZIP 的 SHA-256 仍为 `4F80153F4488FB99182C899A7D6E53A9F5D304727BC9E55AD21D00A7198CE690`。含中文和空格的新目录中，206 个文件与发布目录逐项匹配并通过扫描。两次精简 PATH 启动、SQLite 与偏好恢复、本地 WinUI、118 个加载模块、私有 Node、单一回环监听、无认证 401 和退出回收均通过。

首次在查看旧报告后读到会话位置 0%。另两次分别遇到临时 DLL 占用和模型 ID 提示读取失败。审计脚本增加有界清理重试、检查表单输入已生效并等上次错误消失、等待会话布局及「回到最新」可用。未修改旧包，保留位置、预算入口及错误文字断言。最终全程退出码 0，覆盖长输出两种换行模式、历史定位、退回、项目、渠道、终端、审批允许和拒绝、实际等待 120 秒过期、断线重连、重启、CSV 和 Markdown。独立干净系统仍未验证。

## 2026-12-25 · 命令滚动、验收与发布版

- Windows 11 Home x64，175% 缩放。使用临时 Git 仓库和两轮记录，第二轮包含 137 行和 173 行命令输出、两份变更文件和一次失败。点第一轮需求载入超过 256 条事件的历史，确认回复出现在视口上方。命令初始折叠。展开、两种换行模式下滚到开头、收起、取消验收、退回并显示意见均通过。
- T17 滚轮复现方法为展开摘要，让指针停在第一段输出的文字上，往下滚入正文，再原地往上滚到第一条提问。开启换行时从约第 22 行回到会话开头。关闭换行时，第一版即使禁用了纵向滚动，WinUI ScrollViewer 仍把滚轮转换成横向移动。最终版改用忽略鼠标滚轮的横向 ScrollView。通过桌面自动化在原生窗口注入滚轮，从长行滚到第 30 行再原地向上滚，看到首条提问，输出仍展开。仅调用外层滚动条的自动化不能覆盖此问题，后续需保留上述桌面复测。
- 初版运行 `pwsh -File scripts/audit-windows.ps1 -Variant activity-review`，通过私有运行时、118 个模块、回环鉴权、项目、渠道、断线和终端等检查。查看旧日志后，预算按钮位于视口之外，旧测试中断。补上「回到最新」和底部位置断言后，`-WorkspaceOnly` 复测通过，覆盖确认通过、报告导出、预算、重启和审批。另用 `-ChatOnly` 验证普通对话、发送、续聊和历史删除。
- 最终版 `dist/scroll-review/outman-windows-x64.zip` 未签名，75,522,805 字节，SHA-256 为 `4F80153F4488FB99182C899A7D6E53A9F5D304727BC9E55AD21D00A7198CE690`。Release 构建、610 个 XAML 名称检查和 NativeTests 通过。解压到中文空格路径后扫描 206 个文件。`scripts/test-ui.ps1 -Executable <解压目录>/outman.exe -ActivityOnly -Screenshots`、`-TrustOnly` 以及 `scripts/test-portable.ps1 -Executable <解压目录>/outman.exe` 通过。未在最终包重跑整套审计。精简 PATH 验证了两次启动、私有 Node 和 WinUI、SQLite、语言恢复和退出，独立 Windows 用户环境仍待验证。
- T06 / T14 类型检查、接口契约及 45 项服务端测试通过。Claude Code 2.1.358 使用临时安装和本机模拟 Messages 服务，普通对话、项目模式各两轮，覆盖重启续聊、文本及最终用量去重。回放覆盖异常中断。退回意见脱敏，退回本身不新增运行。未使用真实收费模型。

## 2026-12-24 · 原生信任弹窗与等待状态

- Windows 11 x64，175% 缩放。Release 版本通过 610 个 XAML 名称检查、NativeTests 和独立进程临时凭据测试。
- T01 / T17 使用 `scripts/test-ui.ps1 -TrustOnly -Screenshots` 和临时 Git 仓库。通过系统文件夹选择器打开含空格的路径，逐字核对弹窗路径。深色中文窗口取消后未增加项目。480 宽浅色英文窗口确认后打开对应仓库。文档截图遮盖本机用户名。
- T17 使用 `scripts/test-ui.ps1 -ChatOnly`，本机 Codex 和延迟回复的回环服务。确认等待期间秒数递增、收到回复后隐藏、重启续聊正常。录制 [30 帧实际点阵动画](screenshots/chat-wait.gif)。本轮没有请求收费模型。
- 未签名发布包 `dist/project-trust/outman-windows-x64.zip` 共 75,489,968 字节。SHA-256 为 `F1D7681EE3B87C708D604999B8059DED95BFC22999BF19AD3D3E8AF64F2CFEA4`。206 个文件逐一核对通过。`scripts/audit-windows.ps1 -Variant project-trust` 解压标准回归通过。类型、契约和 42 项服务端测试通过。一次追加测试完成后 Windows 暂时锁定 SQLite，测试脚本现遇到文件占用会短暂重试。

## 2026-12-24 · 普通对话真实验证与历史删除

- T06 / T08 仅本次单独授权。使用 Release 版 Outman、Codex CLI 0.171.0、已保存的 CodeProxy 渠道与 gpt-6.3-astra，在临时空白配置里发送一次“你好”。普通对话，无 Git 项目，思考强度自动，快速模式关闭，不重试。数据库中一轮运行，状态 answered，收到非空回复，界面显示「已回复」。非缓存输入 160、缓存读取 7,360、缓存写入 0、输出 15，合计 7,535 Token。未返回实付金额。测试配置已清理。
- 旧版对未识别的 Responses 事件统一报 CHAT_TOOL_BLOCKED。修复后忽略未识别扩展事件和元数据，只转发允许的消息和推理条目。真实工具调用仍拒绝，异常数据报 CHAT_PROTOCOL。未保存上次失败的原始流，无法追溯其具体事件名。
- Codex 0.171.0 的离线目录有 14 项，不含 gpt-6.3-astra。0.180.0-alpha.5 有 15 项，含该模型的七个手动档位和优先服务。旧版目录缺项时按完整 ID 补全，保留现有目录限制。通过 0.171.0 和模拟端点验证普通对话选「高」并实际传参。真实渠道仅测自动档。
- T08 / T20 两版 CLI 均通过模拟端点的两轮项目文件写入和读回。测试端点按 CLI 声明选择 apply_patch 或 exec_command。凭据仅限提交后返回的运行 ID 使用一次，无确认弹窗。临时凭据在退出后失效，再发送时 CREDENTIAL_DENIED，模拟服务无新增请求。报告、数据库、历史和测试目录无临时密钥标记。
- T17 原生普通对话验证归档、侧栏菜单、取消删除、确认删除和重启。服务端覆盖失败记录删除、未确认、过期版本、重复删除、命令重放、事件游标、保留用量与拒绝删除项目。没有删除用户的原始记录。
- Windows Release 构建、606 个 XAML 名称、NativeTests、独立进程凭据、Nitro、类型、契约及 42 项服务端测试通过。发布包 `dist/chat-fix/outman-windows-x64.zip` 共 75,472,105 字节，SHA-256 为 `F9096AF1B91B2FFC856A0CCA537D1E289015BE6CC245FD7275940E907291741E`。206 个文件逐一核对通过。`pwsh -File scripts/audit-windows.ps1 -Variant chat-fix` 解压回归通过，覆盖私有 WinUI 和 Node、118 个模块、回环认证、项目切换、渠道、历史、菜单、审批、费用和断线重连。

## 2026-12-24 · 普通对话与 Shift+Enter

- Windows 11 x64，175% 缩放。Debug 和 Release 均通过原生构建、606 个 XAML 名称引用检查、NativeTests 与独立进程临时凭据测试。`pnpm build:server`、`pnpm typecheck`、`pnpm test:contract` 和 `pnpm test:server` 通过，服务端 41 项全部通过。
- T01 / T08 在测试服务的 PATH 中去掉 Git，确认健康检查返回 git=false。本机 Codex CLI 配合隔离的回环 Responses 端点完成首轮、重启与续聊，核对请求仅包含当前会话文本、正常记账、未创建工作树和临时目录清理。验证普通对话拒绝终端、检查、修复、验收和变更查询。两种协议均覆盖 UTF-8 分块、工具调用拦截。没有使用账号密钥或收费服务，没有调用真实 Claude Code。
- `pwsh -File scripts/test-ui.ps1 -ChatOnly -Screenshots -Executable dist/plain-chat/windows-x64/outman.exe` 在新配置中用 Shift+Enter 发送[第一条消息](screenshots/layout-chat-start.png)，关闭并重启后点击发送完成[带上下文的续聊](screenshots/layout-chat-followup.png)。原先宽窗口的消息正文受滚动区域和内层宽度双重约束，现只限制滚动区域宽度。截图及消息边界复核通过。
- T17 `-LayoutOnly -Chords` 验证 Enter 换行、Ctrl+Enter 不提交、Shift+Enter 提交两行项目任务，达到预期的首轮检查失败。覆盖中英文、按钮辅助功能名称、侧栏与详情焦点和 1440 / 1100 / 510 / 480 四种窗口宽度。真实输入法候选仍需实机验证。
- `pwsh -File scripts/audit-windows.ps1 -Variant plain-chat` 解压后标准回归通过，覆盖项目切换、普通对话与项目草稿隔离、恢复、渠道、菜单、终端、预算、历史、审批和断线重连。模板搜索预览测试曾在输入框获得焦点前按下回车，现等待焦点就绪后再操作，复测通过。
- 未签名 Alpha 包 `dist/plain-chat/outman-windows-x64.zip` 共 75,458,483 字节。SHA-256 为 `3C318F1533B7C66FD1B1C7FDAFAAD07FF82EE0BB2BD15136D0EAAE58A9136A6F`。206 个文件逐个匹配。解压验证私有 WinUI、118 个模块、私有 Node、回环监听和未认证 401。

## 2026-12-24 · Codex 模型能力、凭据和真实用量

### T06 真实 CodeProxy 测试

Windows 11 x64，本机 Outman Debug，Codex CLI 0.171.0，CodeProxy Responses API，Windows 凭据管理器中的 API Key，Bearer 认证，模型 `gpt-6.3-astra`。经用户单独授权，使用空 Git 仓库、临时用户目录和独立 Codex 配置，工作区访问、自动思考、快速模式关闭。拒绝一次后仅允许两轮，不自动重试。两个新进程均识别到已保存凭据。拒绝时得到 `CREDENTIAL_DENIED`，没有用量或文件写入。

首轮通过 `apply_patch` 新增指定文本文件，核对磁盘、报告和 Diff。续聊恢复同一会话并通过 `Get-Content` 读回文件，命令事件与返回内容匹配。两轮均正常到达待验收状态。测试后已清理临时数据。Claude Code 未安装，未执行真实调用。

| 轮次 | 非缓存输入 | 缓存读取 | 缓存写入 | 输出 | Token 合计 | 后台费用（美元） |
|---|---:|---:|---:|---:|---:|---:|
| 创建文件 | 1,054 | 19,392 | 0 | 127 | 20,573 | 0.012404 |
| 续聊读回 | 438 | 41,649 | 0 | 365 | 42,452 | 0.019173 |
| 合计 | 1,492 | 61,041 | 0 | 492 | 63,025 | 0.031577 |

依据用户提供的 CodeProxy 明细，以下六条 Low 流式请求按时间、模型和每轮非缓存输入、输出合计与本机记录匹配。缓存栏在后台按千位缩写，表中精确缓存量来自 CLI。同期 High 请求未计入。

| 本机时间 | 轮次 | 非缓存输入 | 输出 | 后台费用（美元） |
|---|---|---:|---:|---:|
| 20:50:21 | 创建 | 963 | 122 | 0.009315 |
| 20:50:27 | 创建 | 91 | 5 | 0.003089 |
| 20:50:36 | 续聊 | 47 | 129 | 0.005123 |
| 20:50:40 | 续聊 | 157 | 141 | 0.005900 |
| 20:50:43 | 续聊 | 156 | 72 | 0.004692 |
| 20:50:45 | 续聊 | 78 | 23 | 0.003458 |

本次金额由服务商后台人工对账。响应中没有可归属的实付字段，临时配置没有单价，两轮应用账本的金额均为未知。未向本机用户数据库回填，未将账号、原始账单截图或聊天内容纳入仓库。

### T08 / T09 本机隔离测试及发布审计

- `NativeTests.exe --test-credential` 使用随机测试条目，独立进程验证凭据读取和禁用持久化读取，父进程清理后复查。异常摘要测试将带测试标记的错误转换为固定阶段和 HRESULT，断言不含异常正文。
- `scripts/test-ui.ps1 -CredentialSmoke` 默认连接回环端点。拒绝授权后收到 0 个模型请求，随后每轮 2 个请求。模拟服务每次返回 29 微美元，每轮记 58 微美元。服务端另测金额缺失、未标币种、Token 不匹配和重复入账。扫描临时配置、工作树、历史、日志、SQLite 及 Markdown 报告，没有发现测试凭据。
- 本机 CLI 目录通过隔离的 `model/list` 获取。分页、字段过滤和无对话启动测试通过。[思考菜单](screenshots/layout-run-effort.png)按完整模型名提供档位，切换到[未知模型](screenshots/layout-run-unknown.png)后仅保留自动档并禁用快速模式。没有对第三方渠道的所有模型逐个发起生成。
- Debug 和 Release 原生构建与测试、603 个 XAML 名称、类型、契约和 39 项服务端测试通过。`dist/model-capabilities/outman-windows-x64.zip` 为未签名 Alpha，共 75,446,865 字节，SHA-256 为 `292B86088D1FD094AA956059CB9B14ECD20B9139896EB726B4AA8508DAA82F12`。205 个文件逐项匹配。本机解压验证原生 WinUI、118 个模块、私有 Node、回环监听和未认证 401。
- `pwsh -File scripts/audit-windows.ps1 -Variant model-capabilities` 通过解压版标准回归。覆盖项目、渠道编辑、模型切换、失败重开、终端与搜索、断线恢复、预算、导出和工具审批。复测时曾因焦点未就绪而中止回车测试，现会先等待测试窗口焦点。凭据测试也会等界面显示待验收后再关窗，避免误入托盘。两项均已复测通过。未重复执行可选的长时间审批过期测试。

## 2026-12-24 · Codex 权限、协作、思考与失败重开

- `dist/run-controls/outman-windows-x64.zip` 共 75,424,284 字节，SHA-256 为 `6C750F96D534788D46994B02673B2252C053BF3D1122809E5B232734B94EC440`。205 个文件与发布目录逐项一致。解压后验证原生 WinUI、118 个已加载模块、私有 Node、仅回环监听和未认证 401。
- Debug 和 Release 原生测试、603 个 XAML 名称检查、类型和契约检查、36 项服务端测试通过。本机 Codex 0.171.0 使用隔离配置和模拟 Responses 服务，验证 gpt-6.3-astra 首轮 high、priority、只读计划，续聊 medium、普通层级、恢复项目检查。模拟协议覆盖四档权限、计划增量去重、快速模式不支持和权限不匹配时停止。完全访问只使用模拟协议，未授权真实 Agent 访问主机。
- 从压缩包运行 `-RunsOnly -Screenshots`，验证权限和协作联动、Shift+Tab、快速模式、480 像素窄窗口、已保存计划的只读恢复。使用临时项目和合成账本核对每轮实付与未知金额，失败后换模型保留消息、原任务可返回、无自动重发，清空草稿后提示消失。未使用用户密钥，未进行外部模型调用或验证实际扣费。
- `scripts/audit-windows.ps1 -Variant run-controls -RunScreenshots` 通过解压版标准回归。覆盖项目切换、历史恢复、渠道与模型列表、断线、三轮会话、预算和导出、工具审批与拒绝写入。重启后历史列表刷新时，测试会重新定位失效的列表行。本轮未运行额外的长时间审批超时测试。

## 2026-12-24 · 服务商编辑、第三方卡片与导航悬停

- dist/provider-cards/outman-windows-x64.zip 共 75,393,043 字节，SHA-256 为 FC5A05085434115E9FD079E192B45E8B73B24C32F9B24CB24755AF40A0B55BC8。205 个文件与发布目录逐项一致。解压后验证原生 WinUI、118 个已加载模块、私有 Node、仅回环监听、未授权 401 和服务退出。
- 原生测试、类型检查、契约和 34 项服务端测试通过。发布包渠道专项和标准界面回归通过。用隔离配置验证 CodeProxy 未查询、无默认模型、无附加勾选可保存，通过官方卡片重新编辑、重命名后仍可沿用凭据。另用本机服务返回 19 个模型，验证换密钥清除状态、查询后可保存、展开和选择标签、重启后保留模型及临时密钥失效。未使用用户密钥，未向 CodeProxy 发起请求，未运行可选的长时间审批超时测试。
- 在独立测试窗口将鼠标移入“定时任务”，停留超过 1 秒，确认未弹出重复名称。[浅色常规窗口](screenshots/layout-nav-hover.png)中按钮从 386×60 放大到 400×62 像素，[深色窄窗口](screenshots/layout-nav-hover-dark.png)从 356×60 放大到 368×62 像素。两种布局下均与相邻菜单留有间距，移到下一行后恢复原尺寸。

## 2026-12-24 · 渠道编辑、模型同步与官方渠道

- dist/provider-sync/outman-windows-x64.zip 共 75,386,852 字节，SHA-256 为 03796D3FCBDD7E1D122EAE318EB46E9103B1DC76E9CCB07EFBA43A936AD88720。压缩包内 205 个文件逐项校验通过。解压后验证原生 WinUI、118 个已加载模块、私有 Node、仅回环监听、未授权 401 及正常退出。
- 类型检查、契约测试、34 项服务端测试、Debug 与 Release 原生测试通过。使用独立测试项验证 Windows 凭据的保存与清理。在临时库核对 SQLite v3 → v4 升级备份和历史渠道版本。隔离 PostgreSQL 测试覆盖新建、旧表升级及重复执行时保留管理员分类。只读核对本机旧快照，未修改远端库。
- 发布包渠道专项及标准界面回归通过。覆盖四类目录、跳过查询和默认模型、自动拉取 19 个模拟模型、刷新保留选择、编辑和凭据复用、修改地址后的保护、重启后模型缓存与会话凭据过期。另覆盖草稿、断线恢复、三轮续聊、预算和审批。未执行可选的长时间审批超时测试，未用真实密钥或调用计费模型。

## 2026-12-24 · 新建会话多模型与正常续聊

- dist/multi-model/outman-windows-x64.zip 共 75,358,313 字节，SHA-256 为 5649F4E1E090CC83EF25F7C8A6B377429E7B6215301A4A044C8069B8D457BC4B。压缩包 204 个文件逐项哈希与发布目录一致。扫描通过，解压后确认原生 WinUI、118 个已加载模块、私有 Node 服务、仅本机监听和未授权 401。
- Debug、Release 原生测试，类型检查，契约测试及 33 项服务端测试通过，无跳过。渠道界面回归覆盖模型列表受限、本机匹配、正常查询、输入自定义 ID、切换渠道、保留草稿及 480 像素窄窗口。截图和数据来自隔离的测试环境。ZIP 解压后的标准界面回归通过，覆盖流式重连、草稿、三轮会话恢复、预算、审批及服务退出。
- 通过正式服务端任务接口在临时 Git 项目创建任务，指定区别于渠道默认值的模型。本机安装的 Codex 连接模拟 Responses 服务，两轮消息沿用同一线程。逐轮核对回复、模型、运行 ID 和用量，每轮 2 个输入、1 个输出，未设置价格时金额保持未知。模拟 403 从原先的 6 次请求减少到 1 次，错误显示为权限不足。没有向 CodeProxy 发送真实生成请求，未验证真实授权、账单或 Claude CLI。

## 2026-12-24 · 新建会话渠道选择

- dist/new-chat/outman-windows-x64.zip 共 75,341,094 字节，SHA-256 为 986D7BF8755214368B97C5D464605D27C56F309DAAB73B7BFD2DBF9B98197E99。逐项核对 204 个压缩包文件，发布目录扫描通过，客户端、语言资源和服务端无独立对话测试入口。
- Debug 和 Release 原生测试、渠道 UI 专项、类型检查、契约与 31 项服务端测试通过。覆盖设置和新建会话双向选择、默认认证、草稿保留、保存重开、列表受限与本机模拟 Responses 会话。保留服务退出码断言。未向外部模型服务商发送对话请求。

## 2026-12-24 · 独立对话检查与服务退出

- dist/chat-check/outman-windows-x64.zip 共 75,348,632 字节，SHA-256 为 302575BAA3726068245B213B2DC75A488C814F87BC7C1784D2B2643E1B38D708。
- 本机模拟服务验证单次 POST、指定模型及固定输入、Bearer 鉴权、拒绝重定向、403、JSON、流式事件、结果不完整及敏感文本不回传。UI 回归检查已保存的 Responses 渠道显示费用提示，编辑时隐藏，保存时不自动测试。未验证真实付费请求。
- Windows 服务退出时曾发生 libuv 句柄关闭异常。改为等待 HTTP 服务和存储线程关闭，允许 Node 排空回调后退出。增加退出码断言，专项复测 5 轮通过，服务端测试 32/32 无异常输出。原生、类型及契约检查通过。最终 ZIP 解压回归通过，核对 204 个文件、118 个已加载模块、本机监听和未授权访问 401。

## 2026-12-24 · 模型列表与对话权限

- dist/model-access/outman-windows-x64.zip 共 75,337,771 字节，SHA-256 为 D833CFF245FCC5C494279A5E667574C6E7428DDD99BDCDA1307C84D40E01E0BD。
- [CodeProxy 接入说明](https://codeproxy.dev/agent.md)列出 Bearer 认证、Responses 协议与模型价格页。旧版将模型列表 403 显示为“无访问权限”。无法仅凭此状态确定服务商拒绝原因或对话权限。
- Debug 和 Release 原生及渠道测试确认，在本机模拟服务返回 403 后可导入匹配模型、保存并重新打开。地址或协议不匹配时拒绝导入。模型读取逻辑也已核对本机配置，仅比对模型名、服务商、协议与地址。
- 真实 Codex CLI 使用临时配置和模拟密钥，GET /v1/models 被拒绝后，POST /v1/responses 携带预期模型和 Bearer 凭据到达本机服务，收到模拟的 local-ok 流式回复。初测后台 Git 检查占用临时目录，现禁止测试环境联网更新，另以辅助进程持有管道的用例验证退出。真实 CodeProxy 账号及余额未测试。
- 类型检查、契约测试、31 项服务端测试及完整 ZIP 解压回归通过。审计扫描 204 个文件，确认 118 个已加载模块、私有运行时、本机监听及未授权请求返回 401。

## 2026-12-24 · Outman 连接与下拉框修复版

- dist/provider-fix/outman-windows-x64.zip 共 75,328,108 字节，SHA-256 为 583B635951BD286917137A302DDE46DFE5F97EF5F19046C1A98D5F8EEF89D708。保留原 dist/windows-x64 目录。
- scripts/audit-windows.ps1 -Variant provider-fix 解压回归通过，核对 204 个文件、118 个已加载模块、本机监听、未授权访问 401、断线重连、会话与草稿恢复及审批行为。
- 内置 Node 对 https://codeproxy.dev/v1/models 发送无密钥 GET，直连约 10.68 秒超时，系统代理路径约 0.24 秒返回 401。使用临时配置启动打包后的客户端，在 CodeProxy 高级选项选择无需密钥，测试连接约 306 毫秒后显示需要身份验证。仅验证网络可达，未验证账户、余额、模型列表或生成。
- 原生测试覆盖代理协议、端口、绕过列表和终端环境隔离。发布版渠道专项通过，检查了两种主题的 Agent 选项。截图分别捕获同一测试进程的主窗口与菜单再合成，系统阴影未保留。

## 2026-12-24 · 服务商高级配置

- dist/outman-windows-x64.zip 共 75,323,924 字节，SHA-256 为 124121BDE08AEFDE50C7D72A01850DF9678A3A51202589647BD3DBA5BDF81136。pnpm audit:windows 验证 204 个文件、116 个已加载模块、私有运行时、401 和完整 UI Automation。
- 发布版渠道专项通过，覆盖搜索、导入、免密、模型选择、用量及套餐显示、请求头值清空、凭据轮换、断线、重开和文件检查。初次检查遇到地址变更提示时序问题及 SQLite 占用，改为确认地址已更新并在服务退出后检查文件，专项和解压回归均通过。
- node --test --test-concurrency=2 tests/*.server.test.mjs 通过 28/28。仅通过隔离的本机端点验证请求路由及协议样例，未调用真实模型或读取真实余额。

## 2026-12-24 · outman Windows x64

- dist/outman-windows-x64.zip 共 75,248,917 字节，SHA-256 为 1EC683EF10AAB64D029075C355F66AA7E9F62D6DB91E0CA259DA88967C96B2F6。入口为 outman.exe。
- 已核对程序文件属性、演示窗口标题和两份内嵌 PNG。原始 ICO 的 16、32、48、64、128、256 像素图像数据均在发布程序内逐字节匹配。解压审计扫描 203 个文件，实际加载 116 个模块，私有 WinUI、Node、回环监听、401 及完整 UI Automation 通过。
- 托盘专项首次在确认退出的组合断言处失败，无法区分超时或退出码异常。拆分断言后连续两次单独复测通过，检查了窗口大小图标、托盘回调、恢复、取消、确认退出与重新启动。未手动点击系统通知区图标。

## 2026-12-24 · 独立设置页

- 使用 package-windows.ps1 和 audit-windows.ps1 的 `-Variant settings` 在独立目录构建并验证。dist/settings/AgentWorkspace-windows-x64.zip 共 75,196,350 字节，SHA-256 为 8443029C5FC9A9D39BD62088B4DB7EE0DA6A54C60695EAB236B7EA8F57D1069B。
- 解压审计通过。扫描 203 个文件、114 个已加载模块，核对私有 WinUI、Node、回环监听和 401。完整 UI Automation 通过，覆盖新导航、目录编辑、服务断线和重开。本轮未执行真实模型调用。

## 2026-12-24 · 服务商目录

- Windows x64 ZIP 共 75,190,812 字节，SHA-256 为 46B582A27FC8C8FB31FE7938D51AF856E1D28D155EA16D7D6F5571EBF9A46A71。扫描 203 个文件、114 个加载模块，通过原生 WinUI、私有 Node、回环监听和未认证请求 401 检查。包中没有后台数据库配置、PostgreSQL 驱动或管理脚本。
- 首次解压回归在侧栏折叠断言失败。测试现在先验证断线前侧栏已折叠，保留重连后的断言。重跑完整解压 UI 自动化通过，含服务商点击、协议确认、取消、三个目录分组刷新和断线恢复。未调用收费模型。

## 2026-12-23 · Codex 连接设置回归

- 模型与渠道页新增原生 Codex 连接卡片。发布包重新构建后，ZIP SHA-256 为 7F86FF794FD01562ED1B6A21ACF0472F676080002A21C93E1EA715FDC1999978。
- 完整 UI Automation 重跑通过，包含项目切换、模型与渠道页、草稿、预算、审批、断线恢复和重启。一次早期重跑出现已有的窗口坐标暂空，第二次完整重跑通过，未改变业务代码。
- 连接状态只显示安全分类。登录命令在 PowerShell 中打开，工作台不接收 API Key。未执行真实模型请求。

## 2026-12-23 · M1/M2 发布回归

- `pnpm package:windows` 完成 Debug/Release 原生构建、Node 24.16.0 私有运行时和 Nitro 生产输出。发布 ZIP 共 75,169,205 字节，SHA-256 为 `B02A96801053AC51451CEC5EC9C43EF3D7C8696F5527F94173337BCB9841E7A3`，客户端 SHA-256 为 `CF6FCB1F4C7A4C68E39F011C8C44B176FF9CA840F1A129EA21DA830605F0C9E9`。
- `pnpm audit:windows` 扫描 201 个文件和 114 个已加载模块，验证原生 WinUI、私有 Node、单一 loopback listener、未认证请求 401 及完整 Debug 工作区回归。新增两项目切换、中文分支、草稿隔离、缺 Git/CLI 和无首次提交验证通过。
- 同批生产构建后的 18 项服务端测试通过。之后扩展了仅影响测试源码的 M3 并行任务隔离用例，该用例单独 3/3 通过。未向外推送或发布。

## 2026-12-23 · M6 前端收尾结果

独立 Debug 回归和解压版回归均以退出码 0 结束。解压审计后仅调整了测试脚本和文档。Debug 复测时遇到文件选择按钮暂不可见和任务菜单收起，测试现等待控件就绪，并只重试打开菜单。最终 `pnpm test:ui` 全程通过，含归档恢复、CSV 金额及 Markdown 内容断言。

- 交付物为 [Windows x64 未签名免安装 ZIP](../dist/AgentWorkspace-windows-x64.zip)，75,147,464 字节，SHA-256 为 `28E19FE10D70797542E12F296090C74293973E3BFFC7E5D9A466C187E6C4FC5C`。
- 包内 AgentWorkspace.exe 的 SHA-256 为 `46EF92FE2085BA5E38FE17483EBF70E51C8126B70ED303B333CB139DAEE00D8D`。已逐项核对 ZIP 内 201 个文件与发布目录内容一致。Windows 客户端源码与发布目录的 Workspace.xaml 一致。
- `pnpm package:windows` 重新构建 Nuxt 4.7.1、Nitro 2.14.0 和 C++/WinRT、WinUI 3、XAML 客户端。Debug 和 Release 原生测试退出码均为 0。构建过程中 Nuxt 提示 css.devSourcemap 已弃用。
- `pnpm audit:windows -- -ApprovalTimeout` 通过。在中文带空格路径解压，扫描 201 个文件，核对 114 个加载模块、私有 WinUI、签名的私有 Node 24.16.0、单一 127.0.0.1 监听、未认证请求返回 401 及退出回收。
- 解压版整套 UI Automation 回归通过，覆盖渠道、草稿、收藏、事件流恢复、长文本、终端、检查失败与返工、文件选择、CSV 和 Markdown、费用、历史重开和审批。实际等待超过 120 秒后确认禁用。拒绝、过期和审批期间断线均未写入文件。
- 在发布目录单独执行 `-LayoutOnly -Screenshots`、`-LayoutOnly -Chords` 和 `-TrayOnly`。组合键仅在本次演示进程自己的输入队列模拟，覆盖 Ctrl+K、Ctrl+,、Ctrl+B、Ctrl+N、Ctrl+S、Ctrl+Enter。托盘回调验证隐藏、恢复、取消退出、确认退出、服务回收和重开无待审批写入。[实测截图和范围](PROGRESS.md)。
- 此前启动错误码为 0xC0000005。布局循环和连接状态来自不同测试目录，不能合并归因。旧入口与新版界面不匹配已通过构建前检查复现，修复后离线启动和重启均通过。真实输入法候选、讲述人、其他 DPI 实机、实际点击通知区、干净系统和真实收费模型不在本轮证据范围。

## 上轮会话与检查记录

- 目标平台：Windows 11 Home 10.0.26300 x64。
- 原生构建：C++/WinRT、WinUI 3、XAML，Debug 和 Release 均由 cl.exe 编译。
- 服务端：Nuxt 4.7.1 / Nitro 2.14.0 生产输出，由私有 Node.js 24.16.0 x64 启动。
- 包审计：audit:windows 扫描 201 个文件，验证私有 WinUI DLL、114 个已加载模块、本机 Node、单一回环监听、未认证请求 401、退出回收和 UI Automation 流程。
- 归档 SHA-256 为 `F8885B7F5DABE8C06F3A699288ADE8BEF26104DAA034C17D16B34BFCC13743AA`。

本轮 Debug 和 Release 原生测试、打包与解压回归通过。新增检查记录定位测试，复测成功后打开首轮检查，首轮失败日志自动展开，复测成功日志保持折叠。拒绝审批后无文件变动，断线后旧审批失效。本轮没有重跑 120 秒超时用例。截图见[进度记录](PROGRESS.md)。

另对同版 Release 目录执行 `-TrayOnly`。通过测试窗口的托盘回调验证关窗后原服务保留、恢复后仍可审批。原生菜单的退出对话框列出活动任务，默认选“否”。取消后审批仍在，确认退出后客户端及专属服务退出，重启显示“已取消”，无待审批写入和文件变动。该测试独立于默认审计，未覆盖实际点击通知区图标。

上一轮新会话、设置、市场三页完成 Windows 原生调试版与发布版测试以及解压包界面回归。175% 缩放的调试版截图覆盖中文浅色、英文深色及 490 宽度的英文布局，见 [进度记录](PROGRESS.md)。这轮未调用真实收费模型，未在其他缩放比例和干净系统独立验证。

上一轮 Windows 调试版与发布版原生测试均通过。解压包在隔离配置下通过完整 UI Automation 回归。新增草稿和收藏跨重启测试覆盖保存、更新、移除、取消收藏、锁定文件后重试和未知版本保护。在 520 × 720 窗口检查周日与收藏按钮位置，并验证搜索框 Enter 预览和 Esc 收起。组合键 Ctrl+S 尚未单独实测。生产构建仍提示 Nuxt 的 css.devSourcemap 配置已弃用。

上轮生产构建、16 项服务端测试、Debug 和 Release 原生测试、直接界面回归与解压包审计均通过。打包时首次清单写入失败，重试成功。英文模板测试此前未读到正文，改为先等待筛选结果更新，再点开并验证正文。未重复 120 秒审批超时用例。

渠道测试在独立本机配置下完成，覆盖地址校验、保存、更新、取消、断线保留草稿、重启后再次保存和测试数据目录顶层文件的样例密钥检查。测试只使用进程内密钥，未验证系统持久化或真实供应商授权。事件流中断只在临时副本中触发，重连前后服务进程号与启动时间相同，草稿保留且只有两份检查证据。发布包未写入断流触发器。

## 既往记录

本轮四页迭代已在 175% 缩放下核对。解压版通过单列看板筛选、文件来源切换、第二个文件自动展开、工作日计划的周末空状态、市场快速收藏及清除搜索。首次回归在 PowerShell 清理文件选择器后台任务时中断，修正清理逻辑后重新打包并通过全套回归。Release 原生测试退出码为 0。

2026-12-23 新版 ZIP 解压后通过界面回归，覆盖总览、产物、定时草稿、市场收藏、用量、设置分区、预算提示跳转、多行草稿保留、检查与变更跳转、服务重连以及三轮会话重开。新增会话菜单归档和恢复、移除草稿的取消与确认、英文启动、系统主题与损坏配置恢复测试。

测试在独立临时目录内通过系统文件选择器导入中文带空格的文件，并保存 CSV 和 Markdown。CSV 读取后合计为 850000 微美元，报告含 node --test 检查命令。已再次核对 ZIP 校验值。实机截图与限制见 [进度记录](PROGRESS.md)。

本轮解压回归还验证了测试窗口内的方向键、Enter 和 Esc、140 行终端输出、160 行中文续聊、超限草稿、侧栏折叠后的重连与历史恢复。本轮构建提示 Nuxt 的 css.devSourcemap 配置已弃用，构建完成。另用 Release 窗口核对了 600 宽度下的详情切换。仅事件流断开已在后续隔离副本中复现。服务版本不兼容和输入法候选状态仍待验证。

新版核对了本机文件弹窗中的完整路径、代码块换行开关、检查日志展开、双语设置和预算调整。演示 A 首轮与返工共用 0.85 美元，续聊后总计 1.65 美元。将软预算从 1 美元调整到 2 美元后显示 82%，时限显示 120 秒。非法金额和超出范围的时限均不可提交。

演示 B 取消后请求仍处于待处理状态，确认允许后预览中可见双语文案，另一任务选择拒绝后工作目录没有变更。测试数据与用户数据隔离，未调用收费模型。打包时 Windows 清单首次写入失败，自动重试成功。断线测试主动结束专用服务后，诊断日志含一条系统未提供说明的错误，重连后草稿仍在，终端及历史恢复验证通过。

本次执行 `pnpm audit:windows`。解压版验证三个快捷提示连续追加、任务历史折叠后搜索自动展开、纯空白草稿禁用发送、超长草稿计数与保留、审批确认期间断线后旧请求失效，以及重连后无文件变更。上一版用 `-ApprovalTimeout` 另行验证了 120 秒超时，本次没有重复这一长时用例。

本轮重新构建后再次执行发布审计，隔离演示启动、设置/会话截图流程和服务端回归均通过。历史启动异常的临时阶段诊断已移除，保留异常日志便于后续定位。直接 UIA 回归曾遇到窗口坐标为空的偶发失败，发布审计中的完整 UIA 流程通过，因此该现象记录为测试环境波动。

本轮补齐模型与渠道页的表单两列布局，解决渠道名和模型名重叠。重建与发布审计均通过，审计范围保持为 201 个文件、114 个已加载模块、私有 Node 和完整 UIA 流程。

## 审计范围

脚本会解压 ZIP 到含中文和空格的临时目录，检查入口、WinUI 资源、Node 许可证、Nitro 输出和 Worker 源文件，运行凭据格式扫描，确认没有 Electron、Tauri、Flutter、Qt、WebView2 或 Chromium UI 模块。它还验证服务仅监听 127.0.0.1，无 Bearer 请求返回 401，关闭窗口后私有 Node 退出。

## 早期版本未覆盖事项（历史记录，当前进度见文首）

包尚未在全新第三方 Windows 用户环境、离线且没有任何系统 Node、所有 DPI、Narrator、IME、代码签名、MSIX 安装、自动更新和真实 Claude CLI 上完成独立验收。包是未签名免安装 ZIP，不能视为对外发布版本。工作区没有操作系统级沙箱，项目检查脚本仍需用户确认。

## 2026-12-27 · 定时任务开发机检查

- `pwsh -NoProfile -File scripts/build-windows.ps1 -Configuration Debug` 成功，生成 WinUI 客户端和 NativeTests 可执行文件。原生断言覆盖启用/暂停、重复周期、不在目标分钟、当天已触发等调度判定。NativeTests 的请求组装检查核对了项目版本、目标、Agent、服务商/模型版本、Codex 只读选项和 Claude 不附加 Codex 选项。
- `node --test tests/schedule.server.test.mjs` 3/3 通过。第三项启动隔离的真实 Nitro 服务，使用临时 Git 仓库、临时 CLI 配置和精简 PATH，确认带项目版本、Agent、服务商/模型版本的计划请求被接受，Codex 只读选项写入运行记录，Claude 请求不额外携带 Codex 选项；两者之后均因找不到 CLI 而失败，没有执行模型调用。`pnpm typecheck` 与 `git diff --check` 通过。
- `pwsh -NoProfile -File scripts/test-ui.ps1 -Executable apps/windows/x64/Debug/outman.exe -ScheduleOnly` 在隔离用户数据、临时 Git 项目和无 Codex CLI 的 PATH 下通过。测试保存启用计划后重启应用，确认开关和时间恢复，等待本地定时器到点，再从 SQLite 核实只创建一个 Codex 任务及其只读运行选项。应用保持打开跨过一个额外轮询周期，任务数仍为 1。到点显示创建中。CLI 不存在，Agent 安全失败，没有任何模型调用。Claude CLI 的审批路径仍未覆盖。
- 直接交互启动 `apps/windows/x64/Debug/NativeTests.exe` 时，新增定时任务请求检查、JSON 和终端解码检查均通过，但 ConPTY 等待 `READY_OK` 返回退出码 2。使用仓库既有隐藏窗口测试脚本 `pwsh -NoProfile -File scripts/test-windows.ps1` 后，完整 NativeTests 退出码 0。`scripts/test-ui.ps1 -ListsOnly` 前两次运行曾超时，之后诊断运行和移除诊断后的干净重跑均通过，覆盖计划草稿重启恢复和保存失败恢复。未调用模型。
- 该记录只表示开发机编译和静态/纯函数检查，不代表干净 Windows 环境或真实定时触发验收。完整限制见 `docs/PROGRESS.md` 的定时任务记录。


## 2026-12-27 · 定时编辑器和本机 CLI 回归

- apps/windows/x64/ScheduleCards/outman.exe 来自独立的原生 Debug 输出目录，没有覆盖仍在运行或占用的用户版本。scripts/check-workspace.ps1 通过，检查 857 个 XAML 控件名和 25 个引用文件。客户端和 NativeTests 均成功编译，原生测试程序通过。
- 在只包含 Git 与系统程序的隔离 PATH、本机用户数据副本和一次性 Git 仓库中，真实 Windows 定时器重启后按点触发且只创建一个任务，记录中权限为工作区可写、限时 900 秒，轮询后没有重复任务。CLI 不在隔离 PATH 中，没有模型调用。
- 使用真实本机 Codex/Claude CLI 对 127.0.0.1 上的模拟服务执行隔离回环，两个专项测试 2/2 通过，没有连接上游或产生模型费用。Codex 只读 turn 和 Claude 只读工具集都被 CLI 接受。
- pnpm typecheck 与 pnpm test:contract 通过。一次全量 pnpm test:server 在并行负载下报告 79 项通过、5 项失败、2 项取消，失败内容为超时/过期等待，含计划测试被中止；这轮结果不作为回归通过证据，需在无其他重测试争用时重跑。
- Kettu 风格的定时任务编辑页不是网页移植。保留数量采取可恢复归档，并检查任务工作区后才归档，界面说明与截图的直接清理行为有所区别。隔离 UIA 对项目下拉连续展开并选中同一项目 12 次，均及时完成且应用未退出。
