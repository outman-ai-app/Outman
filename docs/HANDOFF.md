# Outman 开发交接

更新于 2026-12-25。下一次从 **T18 干净 Windows 11 环境验证** 接手，并补跑最终包完整审计。沿用已有工程和验收编号，最终目标仍是 V3 规定的 Windows 原生客户端与本机服务端全部 P0。

## 1. 新会话从这里开始

1. 在 `C:\Users\25003\IdeaProjects\Outman` 打开 PowerShell。先看适用的 AGENTS.md 和本地变更，完整阅读根目录 [CODEX-BUILD.md](../CODEX-BUILD.md)。重点核对第 03 节阶段退出条件、第 11 节 T01–T22 和第 12 节交付要求。
2. 看 [PROGRESS.md](PROGRESS.md) 顶部最新记录、文末状态表及下一项，再看 [AUDIT.md](AUDIT.md) 最新证据、[INTEGRATIONS.md](INTEGRATIONS.md)、[README](../README.md)、[项目脚本](../package.json) 和相关测试。按实际代码核对，保留未提交改动。
3. 交接时分支为 `main`，已推送的代码基线为 [b6d2fee](https://github.com/outman-ai-app/Outman/commit/b6d2fee664be574810077eda543e7f9d93d16ee3)。交接文档在此提交之后新增。若已有更新，接着最新进度走，不要回退到该提交或重建项目。
4. 本文记录交接时点。范围和验收标准以 V3 为准，已明确的产品调整见第 4 节。后续进展以代码、实际测试和更新后的进度文档为准。

## 2. 最终交付和架构

用户在 Windows 11 x64 资源管理器中启动自包含 Alpha，打开已有 Git 仓库，让 Codex 和 Claude Code 并行处理独立任务。能够审批或拒绝操作、停止运行、看用量和预算、查看文件和 Diff、复现检查失败、返工重测、对具体快照人工验收并导出报告。重启或服务中断后可恢复历史，任务不污染用户主工作目录。

- Windows 客户端固定使用 C++/WinRT、WinUI 3、XAML。系统集成、窗口、凭据和 ConPTY 保持原生。禁止 Electron、Tauri、Flutter、Qt、WebView 或网页承载桌面界面。
- 服务端固定使用 Node.js、TypeScript、Nuxt 4、Nitro。桌面启动本机私有服务，通过回环 API 与 SSE 通信。业务逻辑放在可复用的服务端包内，供其他原生客户端使用。保持现有鉴权、权限和进程隔离。
- 应用本机数据使用 SQLite，由服务端写入。PostgreSQL 只管理公开服务商目录，使用[独立 SQL](../database/)和[数据库说明](DATABASE.md)。本机配置文件为 `.env.catalog.local`，无需为此次交接读取、打印或提交其内容。
- 本期只做 Windows 与服务端 P0。暂缓其他客户端、云同步、团队账号、支付、市场安装、自动调度、自动合并等。已有模板和计划草稿维持现状。签名、MSIX 和自动更新另排。

## 3. 当前进度与剩余八项

前端原定页面和交互清单 **100%**。V3 验收共 **14 项通过、7 项部分通过、1 项未验证**。页面清单完成不代表整体验收结束。每项的原始条件见 [V3 第 11 节](../CODEX-BUILD.md)，逐项证据见 [进度表](PROGRESS.md#t01t22-状态)。

| 阶段 | 已有成果与通过项 | 还需完成 |
|---|---|---|
| M1 从项目到报告 | 原生窗口、本机 API、SQLite、独立 Git Worktree、流式输出、Diff、失败重测和恢复。T01、T02、T03、T21 通过 | 保持主路径回归 |
| M2 真实 Codex | T04、T05 和 T06 的 Codex 部分通过。已有真实写文件、续聊读回、用量证据 | 不重复消耗已用完的授权 |
| M3 双 Agent 并行 | 已有 Claude Code 适配、渠道、并行调度、参考栏、收件箱和终端。T08 通过 | T06、T07 部分通过 |
| M4 成本与预算 | 价格版本、用量去重、预算提醒和阻断。T09、T10、T11 通过 | T12 部分通过 |
| M5 验收与返工 | 检查、快照失效、人工决策、导出。T13、T14 通过 | T15 部分通过 |
| M6 可交付 Alpha | 恢复、依赖和回环鉴权已验证。T16、T19、T21 通过 | T17、T20、T22 部分通过，T18 未验证 |

### 接下来的执行顺序

1. **T18 优先。** 先确认是否有可用的独立、干净 Windows 11 x64 普通用户环境。同时对最后的 `scroll-review` 包补跑完整审计。干净环境中从资源管理器打开含中文及空格路径的解压包，确认无需全局安装 Node、pnpm、VS 或 Nuxt，验证离线启动、缺 Git/CLI 提示。准备 Git 后验证建任务、SQLite 恢复、ConPTY、凭据、API、升级及正常退出。记录 OS、权限、已安装前提、启动方式、包哈希和结果。精简 PATH、临时配置及开发机回归只能作补充证据。缺独立环境时保留 T18 未验证，继续下面可独立执行的工作。
2. **T06、T07。** Claude Code 2.1.358 已用真实 CLI 配合本机模拟 Messages 服务完成普通对话和项目各两轮、重启续聊、用量去重。真实 Claude 模型写入文件、核对磁盘和 Diff、原会话读取仍缺单独授权和可用渠道。先补双栏交错事件、切换焦点、审批归属、第三任务排队取消、终端交互输入、中文、Ctrl+C、尺寸变化和正确工作目录。检查当前固定参考栏是否满足 V3 双栏要求。
3. **T12、T15。** 补并发预算争用、中断后迟到用量及旧运行事件隔离。核对日月边界、追加额度、无定价、清空金额只保存时限，以及返工上限、同错无变化、预算阻断和新报告不被旧事件覆盖。区分回放和真实供应商证据。
4. **T17、T20。** 补不同 DPI、跨屏缩放、真实中文输入法候选、标题栏拖动、Narrator、真实通知区点击、托盘恢复及退出。复核凭据拒绝、断线重连和长会话。已有 175% 缩放、四种窗口宽度等证据。
5. **T22 和最终交付。** 核对全新目录的生产 Nitro、共享契约、迁移、恢复、双项目和进程隔离。对同一候选包回归全部相关测试和 V3 第 11 节双任务离线演示。逐项保留证据，不能用模拟结果代替实机或真实模型。未满足条件的项目继续列出缺口。

## 4. 已确认的产品决定

- 品牌为 **Outman**，程序入口是 `outman.exe`。保留内部工程名 AgentWorkspace。参考 Kettu 的工作区及 Codex 的会话交互，保留现有品牌图标、原生组件和中英文主题。
- 普通对话无需 Git。**Shift+Enter 发送，Enter 换行**。支持续聊、等待动画、归档和删除普通对话。保留用量。没有额外的测试对话入口和每轮凭据确认弹窗，工具审批、项目信任和高权限确认仍保留。
- Agent 与模型服务商分开。Outman 官方渠道、合作伙伴、常用、编程套餐可由目录配置，第三方服务商展示本地已保存渠道。CodeProxy 地址为 `https://codeproxy.dev/v1`。允许不查模型直接保存、编辑已有渠道、按需获取模型。已保存密钥显示掩码和状态，连接配置变化后重新输入。
- [连续工具事件](screenshots/layout-activity-review.png)默认折叠。展开命令输出时整个会话统一纵向滚动，取消换行只保留横向滚动条。保留历史阅读位置和「回到最新」。回归时让指针停在 137 行或 173 行输出上原地滚过顶部，换行开关两种情况都测。仅调用外层滚动条会漏掉滚轮被横向控件拦截的问题。
- 验收用于核对当轮交付。点击[需求标题](screenshots/layout-review-first.png)跨页定位回复，核对文件、检查和人工结论。[开始验收](screenshots/layout-review-decision.png)默认取消，明确通过或退回，可填意见。退回本身不调用模型，手动修复再带入意见。历史报告保留证据和文件清单，不能还原完整历史源码。

## 5. 本机运行和验证

交接时为 Windows 11 Home x64，Node.js 24.16.0，pnpm 10.8.1。客户端入口在 `apps/windows/AgentWorkspace/main.cpp`，界面在同目录 `Views/`。重点文件包括 `Workspace.xaml`、`Conversation.inl`、`Activity.inl`、`Commands.inl`。服务入口在 `apps/server/`，业务、协议适配和存储分别在 `packages/core/`、`packages/adapters/`、`packages/storage/`，共享契约在 `contracts/v1/`。

最终本机未签名包为 `dist/scroll-review/outman-windows-x64.zip`，入口为 `dist/scroll-review/windows-x64/outman.exe`。SHA-256 为 `4F80153F4488FB99182C899A7D6E53A9F5D304727BC9E55AD21D00A7198CE690`。产物和 `.tools/` 未入 Git。新检出缺少旧包时构建新候选并记录新哈希，保留已有包。

**第一轮核对与审计**，在项目根目录按条件执行。

```powershell
git status -sb
git log -1 --oneline
pnpm doctor
if (Test-Path 'dist/scroll-review/outman-windows-x64.zip') {
    Get-FileHash 'dist/scroll-review/outman-windows-x64.zip'
    pwsh -File scripts/audit-windows.ps1 -Variant scroll-review
}
```

**需要重新构建或改动代码时**，新检出先执行 `pnpm install --frozen-lockfile`。按顺序运行，每步失败先处理并复测。服务端测试期间不要同时重建 Nitro。UI 测试使用可交互桌面，串行运行。开发入口为 `pnpm dev`，离线演示为 `pnpm demo`。

```powershell
pnpm build:server
pnpm typecheck
pnpm test:contract
pnpm test:server
pnpm build:windows
pnpm test:windows
pnpm test:ui
pwsh -File scripts/package-windows.ps1 -Variant p0-next
pwsh -File scripts/audit-windows.ps1 -Variant p0-next
```

- 上轮类型、契约、服务端 45/45、Release 原生测试通过。Claude 测试依赖临时 CLI，路径为 `.tools/claude-check/node_modules/@anthropic-ai/claude-code-win32-x64/claude.exe`。存在时可仅为测试进程将其目录加入 PATH。缺失时看跳过项，不改全局设置。
- 最终包扫描 206 个文件，通过两次精简 PATH 启动、信任弹窗、长输出与验收专项。普通对话和工作区回归在最后一次横向滚动修复前通过，**最终包尚未完整重跑整套审计**。详见 [AUDIT.md](AUDIT.md)。
- 专项命令为 `pwsh -File scripts/test-ui.ps1 -Executable dist/scroll-review/windows-x64/outman.exe -ActivityOnly`。按需将最后的选项替换为 `-WorkspaceOnly`、`-ChatOnly`、`-TrustOnly`、`-TrayOnly` 或 `-LayoutOnly -Chords`。只在需要刷新示例截图时加 `-Screenshots`。

## 6. 协作和交付要求

- 用中文直接开发，先处理真实问题。每完成一个阶段运行测试、修复并复测，更新 [PROGRESS.md](PROGRESS.md) 的阶段、编号、命令、证据、阻塞和下一步。按需更新 AUDIT、INTEGRATIONS 和 README。每次回复说明实际结果、未验证项、前端完成度和下一步。阶段之间无需反复确认。
- 只用临时仓库、独立配置和专用测试进程。不要在 Outman 源码仓库内启动嵌套编码任务。不要打印或提交凭据、真实对话、数据库、个人配置或安装包。不改全局 CLI 设置。
- 过去 CodeProxy 的两轮项目测试和一次普通对话授权已用完。新会话不沿用旧授权。任何新增付费调用都须单独明确授权，说明渠道、模型、轮数、数据和可能费用。未经授权继续可离线验证的项目。
- 上轮代码已提交并推送，不需要重复推送。后续按 V3 和用户最新明确授权处理提交、推送、发布和 PR。保留用户改动，不强推。

## 7. 可复制的新会话提示词

```text
继续开发 Outman。项目根目录为 C:\Users\25003\IdeaProjects\Outman。请先完整阅读根目录 CODEX-BUILD.md（V3）和 docs/HANDOFF.md，核对 docs/PROGRESS.md、docs/AUDIT.md、docs/INTEGRATIONS.md、README、适用的 AGENTS.md、Git 状态及现有代码测试。交接文档最后的提示词仅作复制模板，无需递归执行。

沿用现有工程和已确认的产品交互。最终目标不变，按 V3 的 M1–M6 和 T01–T22 完成 Windows 11 x64 原生客户端与本机服务端全部 P0。客户端只用 C++/WinRT + WinUI 3 + XAML，禁止跨端 UI 和网页壳。服务端使用 Node.js + TypeScript + Nuxt 4 + Nitro，业务逻辑可供后续原生客户端复用。不重建工程，不回退已有功能，不扩展到 P0 之外。

交接代码基线 b6d2fee 已推送。前端页面和交互清单 100%，验收 14 通过、7 部分通过、1 未验证，以仓库最新证据为准。请直接从 T18 和最终 scroll-review 包完整审计开始。独立环境或付费授权不足时，明确保留未验证项，继续推进 T06、T07、T12、T15、T17、T20、T22 中可独立完成的开发和验证。不要用精简 PATH 或模拟接口替代真实验收。

现在直接动手，不只输出计划。保留我的未提交改动，使用隔离测试数据，不沿用过去的收费授权。每阶段执行测试、修复并复测，更新 docs/PROGRESS.md 和相关证据。用中文说明完成内容、测试结果、剩余缺口、前端完成度和下一步，持续推进到全部 P0 达标或仅剩确实需要我操作的阻塞。
```
