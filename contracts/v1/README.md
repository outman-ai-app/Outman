# Contract v1

所有服务路由使用 /api/v1 前缀。桌面端只通过 HTTP 和 SSE 使用合同，永远不直接读取 SQLite。

## 认证与响应

每个请求都必须带本次实例的 Authorization: Bearer token。服务只接受预期 loopback Host，拒绝 Origin、跨主机重定向、无认证和错误 token。成功写请求返回实体及新 version。失败响应保持结构 code、message、retryable、requestId。

写请求必须提供唯一 commandId。相同 ID 和相同请求体返回第一次结果，重复 ID 配合不同请求体返回 COMMAND_CONFLICT。

## 路由

- GET /health、/agents、/projects、/tasks、/inbox、/usage、/providers
- GET /catalog
- GET /projects/:id/refs
- POST /chats、/tasks/:id/delete、/projects、/projects/:id/tasks、/tasks/:id/runs、/tasks/:id/checks、/tasks/:id/review、/runs/:id/interrupt、/approvals/:id/decision
- GET /tasks/:id、/tasks/:id/diff、/tasks/:id/report、/tasks/:id/export、/tasks/:id/terminal
- PUT /tasks/:id/budget、/tasks/:id/settings、/agents/:id、/providers/:id
- GET /events?after=seq 返回可重放事件查询，生产 SSE 使用同一事件序列和心跳。

## 普通对话

`POST /chats` 创建文本会话。请求包含 commandId、version（0）、goal、agent 以及已保存的 provider。可用 providerVersion 校验渠道版本，model 缺省时使用渠道默认模型。返回 task，mode 和 projectId 均为 `chat`。这是保留的用量分组，不在项目列表内。SQLite 中任务的项目外键为空。worktree、common、base 和 branch 为空字符串。

首轮和续聊复用 `POST /tasks/:id/runs`，读取历史使用 `GET /tasks?conversation=:id` 与 `GET /tasks/:id/conversation`。成功状态为 `answered`，不生成验收报告。运行、停止、归档、预算和用量按任务接口处理。Codex 的 options 如传入，须为只读和默认协作模式。拒绝检查、自动修复、文件变更、终端和验收接口，返回 PROJECT_REQUIRED。普通对话需要已保存的渠道，缺失时返回 CHAT_PROVIDER_REQUIRED。

`POST /tasks/:id/delete` 只删除已停止的普通对话（含已归档对话）。需传入 commandId、当前 version 和 confirmed 为 true。服务端在同一事务中清除会话、关联事件和可重放的正文，保留用量账本并写入不含正文的 task.deleted 事件。删除请求及该对话原来返回 task 的命令重放时返回 `{ deleted: id }`。未确认或尝试删除项目任务返回 INVALID_DELETE，活动中返回 TASK_BUSY。

## 项目与基准

`POST /projects` 需要 `trusted: true`、`version: 0` 和本地绝对路径 `root`。重复打开同一规范根目录会保留项目 ID 并递增版本。只读的 `GET /projects/:id/refs` 重新探测已注册仓库，返回含最新 `head`、`branch`、`dirty` 的 `project` 和按名称排序的本地分支短名数组 `branches`，不会递增版本。未注册的项目返回 404 `PROJECT_NOT_FOUND`。

`POST /projects/:id/tasks` 使用最新项目版本。可将 `base` 设为 `refs/heads/<分支名>` 或提交号，省略时使用 HEAD。版本过期返回 409 `STALE_VERSION`，无效基准返回 400 `INVALID_BASE`。成功后任务的 `base` 为解析出的提交哈希。此操作只创建草稿和独立工作目录，运行需要单独调用 `POST /tasks/:id/runs`。

## Codex 每轮选项和费用

`GET /agents` 的 Codex 条目附带可选 `models` 数组。各项包含 `model`、`efforts`（字符串数组）、`fast`（布尔值）。按完整模型 ID 匹配，不推断别名或前缀。已安装的 Codex 未列出 gpt-6.3-astra 时，以新版 CLI 目录核实的同名记录补全，不覆盖本机已有条目。未识别的模型默认省略 reasoningEffort 并关闭快速模式。CLI 的模型能力不代表渠道保证可用。

`POST /tasks/:id/runs` 可携带 `options`。不传时沿用旧客户端行为。仅 Codex 普通消息支持，修复和其他 Agent 携带该字段返回 `UNSUPPORTED_OPTIONS`。服务端拒绝未知字段，校验后将选项保存在对应的 `runs[].options`。

| 字段 | 可选值 | 省略时 |
|---|---|---|
| permissionMode | read-only、workspace-write、auto-review、full-access | workspace-write |
| collaborationMode | default、plan | default |
| reasoningEffort | none、minimal、low、medium、high、xhigh、max、ultra、persistent | 由 Codex 决定 |
| fastMode | true、false | false |

`plan` 必须同时指定 `read-only`。只读轮次跳过项目检查和自动修复。完全访问每次都要在请求顶层设置 `confirmFullAccess: true`，否则返回 `CONFIRM_FULL_ACCESS`。确认字段不写入任务。模型未启用优先服务时返回运行错误 `FAST_MODE_UNAVAILABLE`。权限检查失败时返回 `PERMISSION_UNAVAILABLE`。

`GET /tasks?conversation=<taskId>` 的 `runUsage` 按 runId 汇总该任务的账本记录。每项含 `units`（input、output、read、write）、整数微美元 `micros` 和布尔值 `estimated`。有任一条记录缺用量或金额时，对应字段为 null。仅全部记录均有实际账单时标为实付。没有记录的轮次不生成条目，客户端应显示未知。

## 模型服务商目录

`GET /catalog` 返回只读的 `{source, catalogs}`。source 为 database（后台导出的本机公开快照）或 builtin（无快照时的内置目录）。每项包含 id、name、baseURL、category、description、badge、icon、enabled、sort、version。只返回启用项，按 official、partner、common、coding 分组，再按 sort 和 id 排序。有效空快照不回退。

后台增改、停用及同步见 [数据库说明](../../docs/DATABASE.md)。本机接口不接受目录写请求。目录不包含凭据或协议承诺，选择后需单独创建个人渠道。

## Agent 渠道

`PUT /providers/:id` 接受 `commandId`、`version`、`name`、`model`、`protocol` 和 `base`。协议为 `anthropic`（Claude Code）或 `responses`（Codex），首次创建传版本 0，编辑传当前版本。服务地址允许 HTTPS 和本机 `http://127.0.0.1`，不接受用户信息、查询或片段。密钥由原生端单独管理，不进入该请求。

可选的 `models` 是最多 500 项的模型 ID 建议列表。保存后按原顺序去重。已有渠道允许单独发送 `commandId`、`version`、`models` 刷新建议，保持版本与任务绑定不变。模型 ID 长度为 1 至 100，允许 ASCII 字母、数字及 `._-/:@+`，拒绝以 `-` 或 `sk-` 开头。模型列表不代表密钥权限。

`POST /projects/:id/tasks` 选择 `provider` 时可附带 `model`，省略则采用渠道默认模型。任务保存模型和渠道版本，续聊、修复及用量归属使用同一模型。旧任务缺少模型时沿用原渠道默认值。默认 CLI 认证由 CLI 选择模型。渠道可在没有默认模型、没有查询列表时保存，`model` 可为空或省略。发起任务时必须有默认模型或显式指定模型。可附带 `providerVersion`，若编辑过渠道且版本不匹配，返回 409 `STALE_VERSION`。非法组合返回 400 `INVALID_MODEL`。运行失败时可从 `runs[].error` 读取稳定错误码，服务商返回的原始错误内容不写入该字段。

可选 options 的地址字段为 anthropic、chat、responses、gemini、balanceUrl、quotaUrl，非空地址须与 base 同源。auth 支持 auto、bearer、apikey、google、none。balance 支持 off、auto、sub2api、newapi。currency 支持 auto、USD、CNY、EUR。quota 支持 off 和 v1，启用时必填 quotaUrl。headerNames 是英文逗号分隔的请求头名称，最多 8 个。拒绝未知字段和保留请求头。请求头值不得通过此 API 传入。

原生客户端通过已有私有管道发送单次查询帧，包含 id、inspect（base、protocol、kind、options）和 key。存在额外请求头时 key 为按顺序包含密钥及请求头值的 JSON 数组字符串。回复按 id 匹配 inspection，分别返回 models、balance、quota 及各项错误码。此查询不写入命令表，不经过 HTTP API。kind 支持 anthropic、chat、responses、gemini，仅用于模型列表。

服务端在版本不匹配时返回 409 `STALE_VERSION`。编辑渠道时若已有任务引用当前版本，服务端在同一事务内保留其原有地址、协议和配置。`GET /tasks/:id/provider` 返回该任务绑定的渠道版本，供原生宿主在提交和取用凭据时核对，不返回密钥。`GET /providers` 只列出当前版本。仅更新密钥无需修改渠道版本。

## 会话历史

GET /tasks?conversation=任务ID 在任务列表的同一次读取中返回指定任务的 conversation。首次打开可传 first 读取第一条任务。无对应任务时省略该字段。原有 GET /tasks 的响应保持不变。

GET /tasks/:id/conversation?before=seq 按任务读取更早的记录，before 是不包含在结果中的正整数游标。省略时读取最新一页。响应包含 taskId、按 seq 升序的 items 和下一次请求的 before。每页至多 256 条，没有更早记录时 before 为 null。

每条记录提供 seq、runId、at、type。run.output 携带 text，run.activity 以 phase 区分 start、output、end，提供 name 和可选的 itemId、text。end 本身不代表工具成功。approval.created 用 approvalId 关联当前审批决定。客户端按 runId 关联任务中的输入和检查报告，按 seq 去重。操作和审批仍由原接口处理。

任务、审批和报告写操作都校验当前 version 或快照 ID。审批同时校验任务、Run、原生请求 ID、过期时间和决策状态。

## 示例

POST /api/v1/projects
{"commandId":"c1","trusted":true,"version":0,"root":"C:\\src\\demo"}

事件样例见 contracts/v1/event.json。seq 是数据目录内递增游标，SSE id 与该游标相同。客户端重连使用最后游标，服务端不会把事件重复计入用量。
