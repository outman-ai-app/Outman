# outman

回复生成时可以向上翻阅历史，点击「回到最新」恢复自动跟随。当前窗口在运行期间还会记住最近切走的三个会话的阅读位置、已加载的历史和命令展开状态。

在主会话中，点击「重新编辑」可把原消息放回输入框，修改后按 Shift+Enter 发送。已有草稿时会先询问。点击「复制回复」可复制该轮正文和 Markdown 代码块，遇到跨页回复请先加载更早内容。

outman 是 Windows 原生优先的本地 AI 编程工作台 Alpha。桌面端使用 C++/WinRT、WinUI 3 与 XAML，随应用启动本机 Node.js、Nuxt 4/Nitro 服务。桌面端不加载网页，也不使用 Electron、Tauri、Flutter、Qt 或 WebView。

## 已实现流程

- [普通对话](docs/screenshots/layout-chat-start.png)无需 Git 项目。安装对应的本机 Agent CLI，在设置中保存服务商，然后选择渠道与模型。输入消息，按 Shift+Enter 或点发送箭头。单按 Enter 换行。普通对话通过所选渠道发送文本，不提供文件操作、终端或自动检查。
- 在「最近对话」点击记录右侧的「…」或右键，选择[删除对话](docs/screenshots/layout-chat-delete.png)。已归档的普通对话同样可以删除。删除后无法恢复本机对话和草稿，用量与费用仍可查询。运行中的对话需先停止。
- [继续对话](docs/screenshots/layout-chat-followup.png)时使用当前问题和最近的完整问答，总计最多 64,000 个 UTF-16 代码单元。历史保存在本机，重启后仍可继续。选择 Git 项目会切到独立的项目会话。从侧栏项目列表选择“普通对话”可以切回。CLI 默认认证可用于项目任务。

- 消息发送后，[点阵动画](docs/screenshots/chat-wait.gif)旁会显示已用秒数和当前状态。关闭页面动效或 Windows 动画后仍可查看计时。
- 打开 Git 项目时，在[确认窗口](docs/screenshots/layout-trust-project.png)核对项目名称和完整路径。仅对可信代码选择“信任并打开”。添加第二个仓库后，可在侧栏切换项目。最近任务按项目显示，总览与收件箱保留跨项目视图。重启后恢复上次选中的项目和会话。
- [收件箱](docs/screenshots/layout-inbox.png)汇总所有项目。点「进行中」「待验收」或待办分类查看对应任务。一个任务同时出现检查失败和预算提醒时，两种分类都能找到它，侧栏只计一次。已有结果的任务可以从「总览」找回。[窄窗口](docs/screenshots/layout-inbox-narrow.png)会将统计分两行显示。
- 点待审批事项可查看原请求，点检查失败或准备失败可查看相应日志。选择「查看并交给原 Agent 修复」会定位到任务中的修复按钮，再点修复才会启动 Agent。点击预算金额可调整对应任务的上限。处理完一项后，其他仍需处理的事项会保留。
- 「今日费用」按本机日期汇总，点击可查看当天所有项目的用量。金额仅合计有价格的记录，含估算或存在未定价记录时会标注。演示金额只供体验。尚未自动接入供应商账单。通过[本地对账接口](contracts/v1/README.md#本地逐笔对账)核对的记录在用量明细和 CSV 中保留原估算与实付差额。
- 在设置的「项目」页选择本地分支或输入提交号，留空时使用 HEAD。新任务从已提交的版本创建独立 Worktree 和分支，主目录未提交的内容不会带入任务。刷新会重新读取分支和工作区状态。
- 要在运行 Agent 前安装依赖或初始化项目，打开「设置 → 项目 → 项目准备命令」。每个步骤填写程序、参数（每行一个）和超时秒数，最多 8 步。例如，已提交 `scripts/setup.mjs` 的项目可以填程序 `node`，参数 `scripts/setup.mjs`。调用本机 npm 时，程序填 `node`，首行参数填可信的 `npm-cli.js` 完整路径，下一行写 `ci`。无需给带空格的路径加引号。请勿填写凭据。
- 保存不执行。新建可写任务时可以选择「准备并开始」「跳过并开始」或取消。只读和计划模式不随首轮运行执行准备。命令失败时不会启动 Agent。已有任务可在「… → 准备工作目录」单独执行，运行中可停止。展开「命令与输出」查看最近一次的日志，点「重新准备」会从头执行，之后由你决定何时发送消息。单独准备会使原验收结果过期，请重新检查。脚本可以访问网络和任务目录以外的文件，请只运行可信命令。
- 新会话草稿、基准选择和检查选项按项目在当前窗口内分别保留。退出会丢弃未发送的文字和这些临时选项。
- 启动离线演示任务，观察真实子进程输出、审批、失败检查、原 Agent 返工、Diff、费用和人工验收报告。
- 在[项目模式](docs/screenshots/layout-home.png)中选择项目和 Agent，用上箭头按钮或 Shift+Enter 发送。点击“读懂项目”“补充测试”“起草文档”可以将提示追加到草稿，离线演示的初始示例会被替换。点击提示不会自动发送。
- [输入框](docs/screenshots/session-draft.png)聚焦时会显示紫色边框。空白内容不可发送。达到 14,000 个 UTF-16 代码单元后显示长度，超过 16,000 时保留草稿并提示分段。
- 点击侧栏的“最近任务”可折叠或展开历史。搜索会展开任务列表。点击[总览](docs/screenshots/overview.png)的统计数字筛选任务，再点同一项恢复全部未归档任务。筛选后可以继续切换列表和看板。没有匹配任务时，可从[空白页](docs/screenshots/overview-empty.png)返回全部或新建会话。
- [产物](docs/screenshots/artifacts.png)提供文档、幻灯片、表格、网页、画布和代码六类起草入口。选择格式会把提示追加到会话。按来源筛选[最近的文件](docs/screenshots/artifacts-changes.png)，点本机文件查看路径，点任务文件打开[对应的变更](docs/screenshots/artifacts-preview.png)。也可以从会话或验收报告的文件清单直接定位。目标文件还没读到时点「加载更多变更」。如果文件已撤回，界面会提示找不到该文件。
- 在定时任务里点项目名，直接在[页内列表](docs/screenshots/layout-schedule-picker.png)选择仓库。悬停可查看完整路径。再点一次项目名或按 Esc 收起列表。保存计划不会切换主工作区的项目。
- 打开已保存的计划，点「运行一次」并确认，即可按原设置新建一个独立任务。暂停中的计划也可单次运行，原定时时间不变。如有未保存修改，请先保存。使用需要凭据的渠道时，须在计划里勾选授权。旧计划没有默认授权，需要核对渠道并重新保存。
- 默认关闭窗口时，只要有已启用的定时计划，Outman 就会隐藏到 Windows 通知区域，继续检查计划。右键托盘图标可查看活动任务、待审批数、已启用计划和下次运行时间，点击相应入口可打开收件箱或定时任务页。要彻底停止调度，请从托盘退出，或在「设置 → 通用 → 关闭窗口时」选择「退出 Outman」。退出不会删除计划。
- 下次运行时间按本地时钟估算。启动、服务重连和系统唤醒后检查当前分钟，错过的分钟不补跑。错过的一次性计划会暂停并标记为已错过。计划未能启动时可点击提醒中的「查看计划」核对原因。已有任务的运行失败提醒会打开对应会话。
- 计划列表显示最近一次提交或运行结果。编辑页底部的「最近运行」最多列出 10 个关联会话，点击可查看输出或处理审批。一次性计划错过时间后自动暂停，不会补跑。若提示提交结果未知，请先检查任务历史，以免重复执行和计费。
- 在[定时任务编辑器](docs/screenshots/layout-schedule-editor.png)设置原样发送的提示词、项目、Agent、渠道/模型及一次、间隔、每天、每周或五段 Cron 计划。保存时可选启用，配置和到点记录在本机保存。Outman 与本机服务都运行时每 15 秒按本地时钟检查，到点创建独立任务。应用关闭期间不补跑。权限可选只读、编辑项目或编辑并运行命令，并分别控制网络、派生子 Agent、最长运行时间和保留数。Codex 使用只读或工作区可写沙箱策略，额外目录只是提示参考，不扩大沙箱；Claude Code 按允许的 CLI 工具集限制，但已允许的 Bash 命令仍可能自行联网。[权限与保留设置](docs/screenshots/layout-schedule-permissions.png)可查看范围说明。超出保留数时仅安全归档同一计划的已结束、无未提交改动和未处理项目的独立任务，数据与证据仍保留。每次定时任务可能产生模型费用。
- [市场](docs/screenshots/market-refresh.png)可按分类或关键词查找本地模板。点击星标保存到本机，重启后可在“收藏”中找到。搜索框中按 Enter 预览首个匹配项，按 Esc 收起预览。点卡片[预览提示](docs/screenshots/market-detail.png)。点击“在新会话中使用”会保留原草稿并追加提示，发送前仍可修改。
- [会话页](docs/screenshots/layout-activity-review.png)将连续的命令和文件操作折叠成一行，显示执行进度、成功数量及失败提示。点摘要展开或收起详情。长输出随会话一起上下滚动，取消换行后可横向滚动。代码块支持复制，消息支持标题、列表、引用、加粗和行内代码。
- 在「验收」点[当轮需求标题](docs/screenshots/layout-review-first.png)回到对应回复。核对文件清单、[检查日志](docs/screenshots/run-log.png)和人工意见。历史报告保留当时的检查证据和文件清单，不能还原当时的完整源码。最新有效结果可查看当前变更。
- 点[开始验收](docs/screenshots/layout-review-decision.png)后可选填意见，空白时不显示意见行。填写后意见随验收结果保存并写入导出报告，再选择「确认通过」「退回修改」或「取消」。退回不会自动调用模型，手动发起修复时会附上退回意见。代码或检查定义变更后需要重新检查。
- [文件变更](docs/screenshots/run-changes.png)展示文件状态、增删统计和新旧行号。每批显示 40 个文件，展开文件后每次显示 80 行。超过 1600 个字符的行会折叠，点「原文」查看已加载的文本，再点「按文件」返回原阅读位置。大变更可分批读取，最多预览 204.8 万个 UTF-16 代码单元。计数仅覆盖已读取内容。工作目录变化后会重新读取当前变更，历史报告不会还原旧源码。
- [工具审批](docs/screenshots/approval.png)先说明用途和可能影响。点「查看命令与详情」可核对原命令，无法判断影响的操作请先核对再决定。点“允许一次”后核对[确认窗口](docs/screenshots/run-approval.png)中的请求和剩余时间。默认取消，取消后请求仍可处理。过期或断线时禁止确认。点“拒绝”直接拒绝这次操作。
- 设置页分为通用、项目、[智能体](docs/screenshots/layout-agents-light.png)、[模型服务商](docs/screenshots/layout-providers-light.png)和当前任务。可从缩略图选择浅色、深色或跟随系统，也可直接切换简体中文和 English。
- 在「模型服务商」中可添加和编辑 Codex 和 Claude 渠道。连接配置未改变时可留空沿用已保存的凭据。Windows 凭据管理器不可用时，密钥只在本次运行中有效。
- Codex 输入框下方可选[思考强度和快速模式](docs/screenshots/layout-run-effort.png)、[权限](docs/screenshots/layout-run-permissions.png)和[协作模式](docs/screenshots/layout-run-collaboration.png)。在输入框按 Shift+Tab 可轮换只读、工作区访问和自动审查。完全访问需手动选择并在发送前确认。计划阶段保持只读，要执行计划请切回默认并核对权限。思考档位优先使用本机 Codex 目录。旧版目录没有 gpt-6.3-astra 时，使用新版目录核对过的[七个档位](docs/screenshots/layout-chat-effort.png)。[未知模型](docs/screenshots/layout-run-unknown.png)保留自动档，仍可手填发送。快速模式需要模型和渠道支持，可能额外收费，切换模型时会自动关闭。
- 对话消息下方不再逐条显示 Token 和费用。输入、输出、缓存读写和已知费用集中在[用量页](docs/screenshots/layout-usage-overview.png)。[失败后](docs/screenshots/layout-run-recovery.png)可点“换模型并保留输入”，核对[新草稿](docs/screenshots/layout-run-retry.png)的渠道、模型和权限再发送。仅复制最后一条失败输入，原会话及工作目录保留。
- 通用设置可保存代码换行和页面动效偏好。会话内点击代码块标题即可折叠，再点展开。任务运行时可用 Ctrl+Shift+F6 停止。
- 从会话的预算提示进入[当前任务](docs/screenshots/task-settings.png)，查看已知费用和软预算使用比例。预算输入整数微美元，填写时同步显示美元金额。单次时限可设为 1 至 86400 秒。留空保留原设置。缺少定价时可先设置时限，部分用量未定价时会显示提醒。
- 在会话顶部选择“…”或右键点击项目任务，选择“打开工作目录”即可用资源管理器查看任务文件。归档只整理列表，工作目录和分支都会保留。在总览的“归档”里可恢复任务。
- 要把成果带回原项目，先在任务目录核对差异并提交需要的文件，再用 Git 审阅任务分支和基准分支，在原项目中手动合入。Outman 不会自动提交、合并、推送或删除分支。
- 只在确认不再需要任务目录时，归档后选择“清理工作目录…”。出现提示后，核对路径和两个分支。未提交、未跟踪、被忽略的文件，未合并的提交，或程序占用等风险都会阻止清理。请先保留需要的内容，结束该任务的终端并暂停其他写入。确认清理无法撤销。之后“恢复历史记录”只恢复列表中的只读记录，仍可查看对话和导出验收报告。
- 使用 Ctrl+B 切换侧栏，Alt+← 和 Alt+→ 后退或前进。Esc 可收起窄窗侧栏、详情栏或退出设置。页面动效遵循 Windows 动画设置。
- Ctrl+N 新建会话，Ctrl+, 打开设置并聚焦当前选项卡。按 Tab 进入设置项。通用设置底部列出[键盘快捷键](docs/screenshots/layout-shortcuts.png)。
- 验收记录按时间排列。点击需求标题定位到对应回复。长需求和意见先显示两行，点击「查看完整需求」或「查看完整意见」即可滚动阅读并复制。超过两条的人工验收条件可展开查看。参见[深色界面](docs/screenshots/layout-review-dark.png)、[浅色界面](docs/screenshots/layout-review-light.png)、[窄窗口](docs/screenshots/layout-review-narrow.png)和[全文阅读](docs/screenshots/layout-review-full.png)。
- 双栏下可以拖动[详情栏分隔条](docs/screenshots/layout-review.png)，也可聚焦分隔条后按 ← 或 → 调整宽度，Home 恢复默认值。重新打开窗口会保留宽度偏好。
- 按 Ctrl+K 搜索，使用 ↑ 和 ↓ 选择任务，Enter 打开，Esc 清空搜索。会话输入框内 Enter 换行，Shift+Enter 发送。终端输入框内 Enter 执行命令。输入法组合期间暂停工作台快捷键。
- [终端](docs/screenshots/terminal-reading.png)保留最近约 64,000 个 UTF-16 代码单元。向上滚动可暂停跟随，点击“最新输出”回到末尾。
- 当前开发版终端默认使用 cmd。在终端内可切换到系统 Windows PowerShell，切换前会提示结束当前任务的终端进程并清空输出，草稿保留。多行粘贴时先预览，再按 Enter 确认执行。控制字符会被拒绝。ANSI 颜色使用原生文字标记，高对比度模式沿用系统配色。
- [并排查看](docs/screenshots/layout-pane-models.png)时点击副栏标题切换，详情和终端跟随当前任务。每项任务分别保留渠道、模型、运行选项、会话和终端草稿。[窄窗](docs/screenshots/layout-pane-compact.png)或高度不足时，输入框上方显示发送目标与另一任务的切换按钮。终端输入框无选区时按 Ctrl+C 可中断前台命令，有选区时复制所选文字。
- 在终端向上翻看历史后，切换任务再打开原终端可回到之前的位置。点击「最新输出」恢复跟随输出。切栏后，后台返工或检查完成时会保留当前发送目标。点击完成通知中的「查看任务」可回到对应会话。
- [连接中断](docs/screenshots/offline.png)时，顶部可手动重新连接。仅实时更新暂停时，重连会复用仍在运行的本机服务。未发送的消息保留在当前窗口内。重连后请先确认任务状态，客户端不会自动重发消息或代为审批。
- 通过 Codex app-server 适配器处理握手、流式消息、审批、续聊、用量、取消和恢复。Claude Code 适配器和 Anthropic Messages 本地兼容端点已提供，真实 Claude CLI 仍需本机安装。
- SQLite 数据、事件和账本由服务端单写入。客户端只通过带 Bearer 的 /api/v1 访问服务。

## 设置项目检查和验收

1. 选择可信 Git 项目，进入「设置 → 项目」，点击「编辑项目检查和验收条件」。程序填 `node`、`git` 或本机 .exe 完整路径。参数每行一个，含空格的参数无需加引号。例如用 `node` 执行 `scripts/check.mjs`，参数第一行填 `scripts/check.mjs`，第二行填 `--strict`。请勿填写凭据，项目脚本会以当前用户权限执行。
2. 每条命令独立设置 1–3600 秒超时。人工条件每行一条。保存只修改本项目的新任务默认值。已有任务请点「为当前任务选择检查和条件」，核对后应用。变更会使旧报告过期，需重新检查。
3. 在「验收」逐条核对人工条件。可退回修改，也可在确实接受风险时选[人工豁免](docs/screenshots/layout-waiver.png)。为每个例外勾选「豁免」，填写本批项目的共同理由，再点「豁免并通过」。原检查失败记录和未验证标记会保留在时间线和 Markdown 中。重新检查需重新确认。
   - 已配置检查但本轮只读时会列出跳过的命令，和「未配置自动检查」分开显示。取消或中断后保留已完成的检查，未取得结果的命令单独列出。此时请重新检查，不能直接验收。
   - 没有运行 Agent 时也可以单独检查和停止。首次独立检查不会自动启动 Agent 修复。自动返工遇到权限拒绝、达到限制、相同快照再次失败等情况会停止，原因可在验收记录中查看。
4. 在通用设置中调整并发任务数（1–8，默认 2）。提高上限可能立即启动队列任务。在「当前任务」设置自动返工（0 为关闭，最多 10 次），可设置项目日预算和本机账户月预算。共享软预算会影响其他相关任务，金额输入整数微美元。
5. 在总览按项目、Agent 和状态筛选列表或看板。用量页支持按项目、任务、Agent、模型、服务商渠道及是否返工组合筛选。CSV 仅导出符合当前时间、会话范围和筛选条件的记录。
   - 想看其他工具产生的用量，在本机模式打开「用量」，将[用量来源](docs/screenshots/layout-usage-source.png)从「仅 Outman」切到「日志 + Outman」。应用记住选择，打开用量页时读取本机 Codex 和 Claude Code 的日志。切回「仅 Outman」即可停止后续扫描。
   - 进入用量页时只请求汇总。停留期间每分钟刷新一次，离开后停止定时刷新。统计卡右上角显示最近刷新时间，点击旁边的刷新按钮可立即更新。刷新保留筛选条件，不会主动展开记录。
   - [查看用量记录](docs/screenshots/layout-usage-activity.png)位于图表下方，点击后按需查询，每次最多 40 条。收起或离开页面后释放已加载明细。直接导出 CSV 可获取当前筛选的全部记录，无需先展开。
   - 合并结果按电脑本地日期展示，支持自选日期、趋势、模型 / 项目 / 智能体 / Token 类型明细和[活动日历](docs/screenshots/layout-usage-activity.png)。记录数与请求次数可能不同。历史缺失、其他设备及云端独有的用量无法从本地日志恢复。
   - 已记账的会话优先使用 Outman 账本。外部记录不计入预算，未定价不按零元处理。套餐卡仅显示本次启动后手动查询的结果。截图使用隔离样例数据。

## 环境和启动

开发构建需要 Windows 11 x64、PowerShell、Git、Node.js 24.16.x、pnpm 10.8.1，以及 Visual Studio 2022 的 Desktop development with C++、MSVC v143、Windows 11 SDK、Windows App SDK 和 C++/WinRT。当前机器用本地已验证的微软工具包编译，未验证 Visual Studio F5 路径。

    pnpm install --frozen-lockfile
    pnpm run doctor
    pnpm build:server
    pnpm build:windows
    pnpm dev
    pnpm demo

发布目录入口是 dist/windows-x64/outman.exe。演示模式使用 %TEMP%\\AgentWorkspace-Demo，正式模式沿用原有的数据目录和凭据标识，数据位于 %LOCALAPPDATA%\\AgentWorkspace。演示不会调用模型或产生供应商费用。

在项目根目录启动已打包的离线演示，依次体验首次检查失败、返工通过和续聊。

    .\dist\windows-x64\outman.exe --demo

演示中选择“B · 文案”可体验写入 messages.md 的审批。选择“A · 计费”可体验首次检查失败和返工。

主题、语言、侧栏状态和窗口尺寸保存在对应数据目录的 window.json。演示与正式模式分开保存。已保存的计划内容和运行上下文以明文保存在 `drafts.json` 中，模板收藏标识保存在 `favorites.json` 中。请勿在计划内容中填写密钥。导入文件的路径仅在当前窗口内保留。

## 真实 Agent

在设置的「智能体」页手选经过确认的 codex.exe 或 claude.exe。检测到 Codex 后会显示连接卡片，可刷新 ChatGPT 账号或 API Key 登录状态。登录按钮只打开 Codex CLI 的登录终端，凭据继续由 Codex CLI 管理，工作台不读取 CLI 私有令牌。

「模型服务商」页按 [Outman 官方渠道](docs/screenshots/layout-providers-dark.png)、合作伙伴、常用和编程套餐分组显示，当前内置 [CodeProxy](docs/screenshots/layout-provider-editor.png)，点击卡片可以预填 https://codeproxy.dev/v1。数据库和迁移说明见 docs/DATABASE.md。Claude 需要 Claude Code CLI。自定义渠道只接受 HTTPS 或本机回环 HTTP，密钥通过 Windows Credential Manager 的私有通道按运行请求，服务端不会写入 SQLite、日志或导出报告。真实联网调用默认不自动执行，任何计费冒烟都需要用户明确打开。

### 添加服务商

- 从目录按名称或域名搜索，或打开[自定义地址](docs/screenshots/layout-provider-custom.png)。[CodeProxy](https://codeproxy.dev/keys) 预设使用 Codex 与 OpenAI Responses。Claude Code 须使用支持 Anthropic Messages 的渠道。保存后会选中渠道并尝试切换到已安装的对应 Agent。切换回 CLI 默认认证可解除绑定。
- “从链接导入”接受纯基础地址或 `outman://provider?baseURL=https%3A%2F%2Fapi.example.com%2Fv1&name=Example&protocol=responses&model=example`。只在输入框粘贴，手动核对后再保存。请勿包含凭据。
- [高级设置](docs/screenshots/layout-provider-advanced.png)允许覆盖同源接口、选择认证和添加最多 8 个请求头。免密接口请明确选择“无需密钥”。
- 可直接添加，无需先查询或填写默认模型。点击目录卡片可编辑从该卡片创建的配置。自定义、导入及无来源标记的旧配置即使地址相同也保持独立。若只保存了 Smoke，输入区会显示 Smoke 和「配置 CodeProxy…」。从官方入口保存后，两条渠道可分别选择。也可在页面末尾的[第三方服务商](docs/screenshots/layout-saved-providers-dark.png)点击卡片修改。新建会话时在输入框下方切换渠道。[密钥框](docs/screenshots/layout-saved-credential.png)显示保存状态，所有凭据留空可以沿用原值。更换地址、协议、认证方式或请求头配置后须重新输入凭据。仅本次运行有效的凭据在退出后失效。
- 新建和续聊时都可以选择已保存的渠道。首次展开没有缓存的[模型列表](docs/screenshots/layout-synced-models.png)会自动查询。可手动刷新或输入模型 ID，发送时需要选定模型。已有会话可在空闲时更换同一 Agent 的渠道或模型，下次发送生效。换渠道需确认，普通对话会带上历史消息，项目任务保留工作目录并新开 Agent 线程。手动修复使用最近一次已提交的设置。发送和手动修复会使用该会话绑定的渠道凭据，不再弹出密钥确认框。完全访问及工具审批仍单独处理。升级前请退出旧版。首次从 SQLite v3 升级至 v4 时会自动备份，详见[渠道版本说明](docs/INTEGRATIONS.md#已保存的模型渠道)。
- 在设置中点击“查询模型”可按需同时查询余额和套餐。点击模型标签可设为默认模型，点击“显示全部”查看完整列表。已保存渠道的连接配置和凭据未变时，成功获取的非空模型列表会同步到新建会话。模型列表接口不代表推理能力，无法列出时仍可手填。OpenAI Chat 和 Gemini 地址仅用于读取模型。余额数值按返回单位展示，指定币种只修改标识，不做汇率换算。New API 原始额度按 units 展示。
- 套餐使用同源 GET 地址，支持根对象或 data 内的 account 与 windows 数组。每项读取 remaining 或 limit 减 used。当前以本机样例验证，尚未核实第三方套餐协议。

## 测试、打包和审计

    pnpm typecheck
    pnpm test:server
    pnpm test:contract
    pnpm test:windows
    pnpm test:ui
    pnpm package:windows
    pnpm audit:windows

构建前会核对界面模块和 XAML 控件名称。可单独运行 `pwsh -File scripts/check-workspace.ps1`。此检查覆盖直接引用的控件，动态创建的卡片和拼接的控件名由界面回归验证。

单独验证布局、键盘焦点和托盘时，可在空闲的 Windows 桌面运行以下命令。`-Chords` 在隔离演示窗口的输入队列中模拟组合键，不向桌面发送全局按键。省略它可单独验证布局。加上 `-Screenshots` 会更新 docs/screenshots 下的布局截图。

    pnpm test:ui -- -LayoutOnly -Chords
    pnpm test:ui -- -ProjectsOnly
    pnpm test:ui -- -TrayOnly
    pnpm test:ui -- -ReaderOnly
    pnpm test:ui -- -ChecksOnly
    pnpm test:ui -- -FiltersOnly
    pnpm test:ui -- -DisplayOnly

`-ReaderOnly` 检查读屏控件名称、快捷键提示与键盘审批流程，实际讲述人朗读需另行验证。`-DisplayOnly` 从测试窗口读取 DPI，在当前系统缩放下验证宽窄布局、最大化还原和草稿。可加 `-ExpectedDpi 120` 要求 125% 缩放，100%、150%、175%、200% 分别使用 96、144、168、192。脚本不更改系统显示设置。`-DisplayPause 12` 让宽窄布局各停留 12 秒供截屏，`-SoakMinutes 10` 额外观察进程、内存、句柄和草稿 10 分钟。

仅在可独占鼠标的交互桌面使用 `-DisplayOnly -DragTitle` 或 `-TrayOnly -TrayMouse`。前者实测标题栏拖动，后者点击通知区图标。要测试解压包，可加 `-Executable` 指向其中的 outman.exe。

如需复测审批倒计时，可额外运行以下命令。它会在隔离演示目录中运行整套界面测试，另等待一次真实的 120 秒超时。

    pwsh -File scripts/test-ui.ps1 -ApprovalTimeout

对解压后的免安装包执行同样的超时检查时，运行 `pnpm audit:windows -- -ApprovalTimeout`。

package:windows 生成未签名免安装 ZIP。当前包路径为 dist/outman-windows-x64.zip，入口为 dist/windows-x64/outman.exe。

2026-12-31 含定时任务单次运行和运行记录的候选包位于 `dist/schedule-runs/outman-windows-x64.zip`，本机入口为 `dist/schedule-runs/windows-x64/outman.exe`。运行 `pwsh -File scripts/audit-windows.ps1 -Variant schedule-runs -ApprovalTimeout` 可复核该包。

2026-12-25 的独立候选包在 `dist/p0-parallel/outman-windows-x64.zip`。完整解压后打开 `outman.exe`，或运行 `.\outman.exe --demo` 体验离线双任务。可用 `pwsh -File scripts/audit-windows.ps1 -Variant p0-parallel -ApprovalTimeout` 复核该候选。验证双终端还需本地编译的 Release NativeTests，详见 [审计记录](docs/AUDIT.md)。

## 安全边界和已知限制

服务只监听 127.0.0.1，拒绝无 Bearer、错误 Host、网页 Origin 和重定向。桌面服务与终端子进程使用受限环境变量、匿名管道和 Job Object。工作区没有操作系统级网络或文件沙箱，用户批准的检查脚本仍可执行任意项目代码。

Codex 和 Claude Code 2.1.358 都已通过 CodeProxy 真实写文件、续聊读取和用量验证。p0-parallel 解压版在独立 Windows 11 x64 普通账户下通过离线首启、Git 任务恢复和微软拼音候选及换行验证。开发机已验证通知区图标、讲述人审批朗读、100% 至 200% 的五档单屏缩放和 175% 下五分钟驻留。异倍率双屏往返待测。开发版终端已验证中文、工作目录、调整尺寸、Ctrl+C、切换 Shell、彩色输出和多行执行确认。剪贴板多行粘贴尚待独立实测。完整状态见[开发进度](docs/PROGRESS.md)、[集成记录](docs/INTEGRATIONS.md)和[审计结果](docs/AUDIT.md)。

这是免安装包。关闭应用后删除发布目录即可卸载。正式数据需要单独删除 %LOCALAPPDATA%\\AgentWorkspace，删除前请导出需要保留的报告。应用不会自动删除用户项目、Worktree 或项目中的代码。
