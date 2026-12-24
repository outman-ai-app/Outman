# 集成记录

## 运行时

| 组件 | 实测版本 | 结果 |
|---|---|---|
| Windows | Windows 11 Home 10.0.26300 x64 | 本机验证 |
| Node.js | v24.16.0 x64 | 本机验证，发布包使用同版本私有运行时 |
| pnpm | 10.8.1 | 本机验证 |
| Nuxt / Nitro | 4.7.1 / 2.14.0 | 生产构建和 node-listener 验证 |
| Git | 2.45.1.windows.1 | Worktree、Diff 和检查验证 |
| Codex CLI | 0.171.0 | 本机模拟 Responses 接口通过首轮、续聊、用量与拒绝请求测试，未验证付费生成 |
| Claude Code | 未安装 | 未验证 |

## CLI 适配器

Codex 通过 app-server stdio JSON 行协议启动。每个子进程只接受当前请求序号的握手、线程和回合响应，通知必须匹配线程与回合。错线程或错回合的审批会拒绝，重复请求不重复弹窗，原生审批失败时也返回拒绝。异常协议或失败回合终止隔离的 CLI 子进程。未知通知不会中断任务。

通过 Outman 保存的 Codex 渠道时，任务使用指定模型，单次运行通过本机动态端口转发请求。设置 request_max_retries 与 stream_max_retries 为 0，避免错误或中断后自动重复发送。该配置仅作用于 Outman 启动的自定义渠道进程。已用隔离的 CLI 配置验证两轮流式输出、同一线程恢复和 403 仅一次上游请求。

设置页会调用 codex login status，只把结果归类为 ChatGPT 账号、API Key、未登录或未知，不把命令输出返回给客户端。登录按钮在 Windows PowerShell 中打开 codex login 或 codex login --with-api-key，输入过程和凭据由 Codex CLI 管理。工作台的受限服务环境不会接收 API Key。

Claude 通过 stream-json 启动，读取 init、文本增量、assistant usage 和 result。自定义渠道使用 Anthropic Messages 兼容端点，默认要求 HTTPS，本机测试允许 127.0.0.1 HTTP。配置中的密钥只经原生宿主私有请求传入单次子进程。

## 进程与端口

桌面宿主创建受控 Job Object，向 Nitro 进程传入一次性 token、实例 nonce、数据目录和协议版本的匿名管道 JSON。服务绑定回环动态端口，启动结果只通过管道返回。客户端使用 WinHTTP，固定 loopback、Bearer、无重定向，并通过 SSE 读取事件和心跳。退出时只回收本实例的进程树。

## 用量和价格

适配器保留输入、缓存读取、缓存写入和输出字段，服务端归一化后按外部会话累计高水位去重。价格存为版本化微美元费率，账单实付可以替换估算但保留差异。没有价格或字段不完整时显示未知或软预算，不记为免费。

## 凭据与可观测性

生产数据、SQLite、Worktree 和报告位于用户数据目录。日志、事件、报告和错误摘要会脱敏。当前版本只记录适配器支持的可观测 token usage，真实供应商账单未接入。任何真实收费冒烟需显式授权，仓库测试均使用临时仓库和 fixture 子进程。
