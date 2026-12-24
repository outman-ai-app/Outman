# outman

outman 是 Windows 原生优先的本地 AI 编程工作台 Alpha。桌面端使用 C++/WinRT、WinUI 3 与 XAML，随应用启动本机 Node.js、Nuxt 4/Nitro 服务。桌面端不加载网页，也不使用 Electron、Tauri、Flutter、Qt 或 WebView。

## 已实现流程

- [普通对话](docs/screenshots/layout-chat-start.png)无需 Git 项目。安装对应的本机 Agent CLI，在设置中保存服务商，然后选择渠道与模型。输入消息，按 Shift+Enter 或点发送箭头。单按 Enter 换行。普通对话通过所选渠道发送文本，不提供文件操作、终端或自动检查。
- 在「最近对话」点击记录右侧的「…」或右键，选择[删除对话](docs/screenshots/layout-chat-delete.png)。已归档的普通对话同样可以删除。删除后无法恢复本机对话和草稿，用量与费用仍可查询。运行中的对话需先停止。
- [继续对话](docs/screenshots/layout-chat-followup.png)时使用当前问题和最近的完整问答，总计最多 64,000 个 UTF-16 代码单元。历史保存在本机，重启后仍可继续。选择 Git 项目会切到独立的项目会话。从侧栏项目列表选择“普通对话”可以切回。CLI 默认认证可用于项目任务。

- 消息发送后，[点阵动画](docs/screenshots/chat-wait.gif)旁会显示已用秒数和当前状态。关闭页面动效或 Windows 动画后仍可查看计时。
- 打开 Git 项目时，在[确认窗口](docs/screenshots/layout-trust-project.png)核对项目名称和完整路径。仅对可信代码选择“信任并打开”。添加第二个仓库后，可在侧栏切换项目。最近任务按项目显示，总览与收件箱保留跨项目视图。重启后恢复上次选中的项目和会话。
- 在设置的「项目」页选择本地分支或输入提交号，留空时使用 HEAD。新任务从已提交的版本创建独立 Worktree 和分支，主目录未提交的内容不会带入任务。刷新会重新读取分支和工作区状态。
- 新会话草稿、基准选择和检查选项按项目在当前窗口内分别保留。退出会丢弃未发送的文字和这些临时选项。
- 启动离线演示任务，观察真实子进程输出、审批、失败检查、原 Agent 返工、Diff、费用和人工验收报告。
- 在[项目模式](docs/screenshots/layout-home.png)中选择项目和 Agent，用上箭头按钮或 Shift+Enter 发送。点击“读懂项目”“补充测试”“起草文档”可以将提示追加到草稿，离线演示的初始示例会被替换。点击提示不会自动发送。
- [输入框](docs/screenshots/session-draft.png)聚焦时会显示紫色边框。空白内容不可发送。达到 14,000 个 UTF-16 代码单元后显示长度，超过 16,000 时保留草稿并提示分段。
- 点击侧栏的“最近任务”可折叠或展开历史。搜索会展开任务列表。点击[总览](docs/screenshots/overview.png)的统计数字筛选任务，再点同一项恢复全部未归档任务。筛选后可以继续切换列表和看板。没有匹配任务时，可从[空白页](docs/screenshots/overview-empty.png)返回全部或新建会话。
- [产物](docs/screenshots/artifacts.png)提供文档、幻灯片、表格、网页、画布和代码六类起草入口。选择格式会把提示追加到会话。按来源筛选[最近的文件](docs/screenshots/artifacts-changes.png)，点本机文件查看路径，点任务文件打开[对应的变更](docs/screenshots/artifacts-preview.png)。如果当前变更的前 40 个文件里找不到这一项，默认展开第一项。
- 在[定时任务](docs/screenshots/schedule.png)中从示例起草计划，填写名称、周期、本地时间和任务内容。保存后从[一周预览](docs/screenshots/schedule-week.png)选择星期几查看当天的草稿，再次点选可清除筛选。点击“保存草稿”或在编辑时按 Ctrl+S 保存到本机。重启后可以继续编辑，草稿不会自动运行。
- [市场](docs/screenshots/market-refresh.png)可按分类或关键词查找本地模板。点击星标保存到本机，重启后可在“收藏”中找到。搜索框中按 Enter 预览首个匹配项，按 Esc 收起预览。点卡片[预览提示](docs/screenshots/market-detail.png)。点击“在新会话中使用”会保留原草稿并追加提示，发送前仍可修改。
- [会话页](docs/screenshots/layout-activity-review.png)将连续的命令和文件操作折叠成一行，显示执行进度、成功数量及失败提示。点摘要展开或收起详情。长输出随会话一起上下滚动，取消换行后可横向滚动。代码块支持复制，消息支持标题、列表、引用、加粗和行内代码。
- 在「验收」点[当轮需求标题](docs/screenshots/layout-review-first.png)回到对应回复。核对文件清单、[检查日志](docs/screenshots/run-log.png)和人工意见。历史报告保留当时的检查证据和文件清单，不能还原当时的完整源码。最新有效结果可查看当前变更。
- 点[开始验收](docs/screenshots/layout-review-decision.png)后可填写意见，再选择「确认通过」「退回修改」或「取消」。退回不会自动调用模型，手动发起修复时会附上退回意见。代码或检查定义变更后需要重新检查。
- [文件变更](docs/screenshots/run-changes.png)按文件展示增删行和行号。点击文件名展开或收起。点击“原文”查看服务返回的文本，再点“按文件”返回预览。若服务已截断内容，计数只包括返回的部分。
- [工具审批](docs/screenshots/approval.png)显示请求来源、分支和操作摘要。点“允许一次”后核对[确认窗口](docs/screenshots/run-approval.png)中的请求和剩余时间。默认取消，取消后请求仍可处理。过期或断线时禁止确认。点“拒绝”直接拒绝这次操作。
- 设置页分为通用、项目、[智能体](docs/screenshots/layout-agents-light.png)、[模型服务商](docs/screenshots/layout-providers-light.png)和当前任务。可从缩略图选择浅色、深色或跟随系统，也可直接切换简体中文和 English。
- 在「模型服务商」中可添加和编辑 Codex 和 Claude 渠道。连接配置未改变时可留空沿用已保存的凭据。Windows 凭据管理器不可用时，密钥只在本次运行中有效。
- Codex 输入框下方可选[思考强度和快速模式](docs/screenshots/layout-run-effort.png)、[权限](docs/screenshots/layout-run-permissions.png)和[协作模式](docs/screenshots/layout-run-collaboration.png)。在输入框按 Shift+Tab 可轮换只读、工作区访问和自动审查。完全访问需手动选择并在发送前确认。计划阶段保持只读，要执行计划请切回默认并核对权限。思考档位优先使用本机 Codex 目录。旧版目录没有 gpt-6.3-astra 时，使用新版目录核对过的[七个档位](docs/screenshots/layout-chat-effort.png)。[未知模型](docs/screenshots/layout-run-unknown.png)保留自动档，仍可手填发送。快速模式需要模型和渠道支持，可能额外收费，切换模型时会自动关闭。
- [每轮消息](docs/screenshots/layout-run-recovery.png)下方列出输入、输出、缓存读写和费用。失败后可点“换模型并保留输入”，核对[新草稿](docs/screenshots/layout-run-retry.png)的渠道、模型和权限再发送。仅复制最后一条失败输入，原会话及工作目录保留。
- 通用设置可保存代码换行和页面动效偏好。会话内点击代码块标题即可折叠，再点展开。任务运行时可用 Ctrl+Shift+F6 停止。
- 从会话的预算提示进入[当前任务](docs/screenshots/task-settings.png)，查看已知费用和软预算使用比例。预算输入整数微美元，填写时同步显示美元金额。单次时限可设为 1 至 86400 秒。留空保留原设置。缺少定价时可先设置时限，部分用量未定价时会显示提醒。
- 在会话顶部选择“…”或右键点击任务，打开重命名、任务设置、检查记录、变更和归档菜单。归档后可在总览的“归档”中恢复。
- 使用 Ctrl+B 切换侧栏，Alt+← 和 Alt+→ 后退或前进。Esc 可收起窄窗侧栏、详情栏或退出设置。页面动效遵循 Windows 动画设置。
- Ctrl+N 新建会话，Ctrl+, 打开设置并聚焦当前选项卡。按 Tab 进入设置项。通用设置底部列出[键盘快捷键](docs/screenshots/layout-shortcuts.png)。
- 双栏下可以拖动[详情栏分隔条](docs/screenshots/layout-review.png)，也可聚焦分隔条后按 ← 或 → 调整宽度，Home 恢复默认值。重新打开窗口会保留宽度偏好。
- 按 Ctrl+K 搜索，使用 ↑ 和 ↓ 选择任务，Enter 打开，Esc 清空搜索。会话输入框内 Enter 换行，Shift+Enter 发送。终端输入框内 Enter 执行命令。输入法组合期间暂停工作台快捷键。
- [终端](docs/screenshots/terminal-reading.png)保留最近约 64,000 个 UTF-16 代码单元。向上滚动可暂停跟随，点击“最新输出”回到末尾。
- [连接中断](docs/screenshots/offline.png)时，顶部可手动重新连接。仅实时更新暂停时，重连会复用仍在运行的本机服务。未发送的消息保留在当前窗口内。重连后请先确认任务状态，客户端不会自动重发消息或代为审批。
- 通过 Codex app-server 适配器处理握手、流式消息、审批、续聊、用量、取消和恢复。Claude Code 适配器和 Anthropic Messages 本地兼容端点已提供，真实 Claude CLI 仍需本机安装。
- SQLite 数据、事件和账本由服务端单写入。客户端只通过带 Bearer 的 /api/v1 访问服务。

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

主题、语言、侧栏状态和窗口尺寸保存在对应数据目录的 window.json。演示与正式模式分开保存。已保存的计划内容以明文保存在 `drafts.json` 中，模板收藏标识保存在 `favorites.json` 中。请勿在草稿中填写密钥。导入文件的路径仅在当前窗口内保留。

## 真实 Agent

在设置的「智能体」页手选经过确认的 codex.exe 或 claude.exe。检测到 Codex 后会显示连接卡片，可刷新 ChatGPT 账号或 API Key 登录状态。登录按钮只打开 Codex CLI 的登录终端，凭据继续由 Codex CLI 管理，工作台不读取 CLI 私有令牌。

「模型服务商」页按 [Outman 官方渠道](docs/screenshots/layout-providers-dark.png)、合作伙伴、常用和编程套餐分组显示，当前内置 [CodeProxy](docs/screenshots/layout-provider-editor.png)，点击卡片可以预填 https://codeproxy.dev/v1。数据库和迁移说明见 docs/DATABASE.md。Claude 需要 Claude Code CLI。自定义渠道只接受 HTTPS 或本机回环 HTTP，密钥通过 Windows Credential Manager 的私有通道按运行请求，服务端不会写入 SQLite、日志或导出报告。真实联网调用默认不自动执行，任何计费冒烟都需要用户明确打开。

### 添加服务商

- 从目录按名称或域名搜索，或打开[自定义地址](docs/screenshots/layout-provider-custom.png)。[CodeProxy](https://codeproxy.dev/keys) 预设使用 Codex 与 OpenAI Responses。Claude Code 须使用支持 Anthropic Messages 的渠道。保存后会选中渠道并尝试切换到已安装的对应 Agent。切换回 CLI 默认认证可解除绑定。
- “从链接导入”接受纯基础地址或 `outman://provider?baseURL=https%3A%2F%2Fapi.example.com%2Fv1&name=Example&protocol=responses&model=example`。只在输入框粘贴，手动核对后再保存。请勿包含凭据。
- [高级设置](docs/screenshots/layout-provider-advanced.png)允许覆盖同源接口、选择认证和添加最多 8 个请求头。免密接口请明确选择“无需密钥”。
- 可直接添加，无需先查询或填写默认模型。点击目录卡片即可编辑同一地址的已保存配置。有多份配置时，先选择要编辑的渠道。也可在页面末尾的[第三方服务商](docs/screenshots/layout-saved-providers-dark.png)点击卡片修改。新建会话时在输入框下方切换渠道。[密钥框](docs/screenshots/layout-saved-credential.png)显示保存状态，所有凭据留空可以沿用原值。更换地址、协议、认证方式或请求头配置后须重新输入凭据。仅本次运行有效的凭据在退出后失效。
- 新建会话时选择已保存的渠道，首次展开没有缓存的[模型列表](docs/screenshots/layout-synced-models.png)会自动查询。可手动刷新或输入模型 ID，发送时需要选定模型。发送和手动修复会使用该会话绑定的渠道凭据，不再弹出密钥确认框。完全访问及工具审批仍单独处理。升级前请退出旧版。首次从 SQLite v3 升级至 v4 时会自动备份，详见[渠道版本说明](docs/INTEGRATIONS.md#已保存的模型渠道)。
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

如需复测审批倒计时，可额外运行以下命令。它会在隔离演示目录中运行整套界面测试，另等待一次真实的 120 秒超时。

    pwsh -File scripts/test-ui.ps1 -ApprovalTimeout

对解压后的免安装包执行同样的超时检查时，运行 `pnpm audit:windows -- -ApprovalTimeout`。

package:windows 生成未签名免安装 ZIP。当前包路径为 dist/outman-windows-x64.zip，入口为 dist/windows-x64/outman.exe。

## 安全边界和已知限制

服务只监听 127.0.0.1，拒绝无 Bearer、错误 Host、网页 Origin 和重定向。桌面服务与终端子进程使用受限环境变量、匿名管道和 Job Object。工作区没有操作系统级网络或文件沙箱，用户批准的检查脚本仍可执行任意项目代码。

Codex 已通过 CodeProxy 真实写文件、续聊读取和用量验证。Claude Code 2.1.358 已通过本机模拟服务的对话、用量和重启续聊测试，尚未验证真实模型写入和读回。干净 Windows 用户环境、其他 DPI、Narrator 和真实输入法仍待验证。终端已验证中文、工作目录、调整尺寸和测试中的 Ctrl+C 路径，完整 ANSI 颜色和所有交互终端行为仍属后续工作。完整状态见 docs/PROGRESS.md，集成细节见 docs/INTEGRATIONS.md，审计结果见 docs/AUDIT.md。

这是免安装包。关闭应用后删除发布目录即可卸载。正式数据需要单独删除 %LOCALAPPDATA%\\AgentWorkspace，删除前请导出需要保留的报告。应用不会自动删除用户项目、Worktree 或项目中的代码。
