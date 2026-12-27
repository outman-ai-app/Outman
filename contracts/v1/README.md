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
- POST /usage/reconcile、/scheduler、/projects/:id/checks、/tasks/:id/settings
- PUT /tasks/:id/budget、/agents/:id、/providers/:id
- GET /events?after=seq 返回可重放事件查询，生产 SSE 使用同一事件序列和心跳。

## 本地逐笔对账

`POST /usage/reconcile` 供已核对账单的本机调用方提交单笔美元记录。要求本次服务认证和用户确认。服务不会登录供应商、验证账单真伪或主动下载。示例中的 ID 需分别换成实际任务、运行、渠道及供应商原始单号。

```json
{
  "commandId": "example-bill-1", "taskId": "task-1", "version": 5,
  "runId": "run-1", "provider": "sample", "providerVersion": 1,
  "responseId": "resp_example", "billLineId": "line_1",
  "inputTokens": 10000, "outputTokens": 2000,
  "currency": "USD", "micros": 27000, "confirmed": true
}
```

- version 为当前任务版本，providerVersion 取该次运行。responseId 与 billLineId 为 1 到 256 位，以英文字母或数字开头，其余允许英文字母、数字和 `_.:-`。输入含缓存，输出含推理，数量和微美元均为非负安全整数。
- 服务按渠道、版本及 Responses 完成事件的响应 ID 摘要定位唯一原账，再核对任务、运行和用量。同一渠道版本内每个账单行只能用于一笔。错误或歧义归属返回 UNKNOWN_BILL，格式或币种错误返回 INVALID_BILL，重用账单行或覆盖金额返回 409 BILL_CONFLICT。不能对外部日志、已删除任务或缺少请求标识的旧数据补记。
- 返回 paid、estimate、difference（实付减估价，无估价时为 null）及 reconciledAt。保留原始发生时间和估价，读取时只采用有效金额。首次入账产生 usage.reconciled，重新核对预算。相同记录重放不增加费用或事件。该操作不更改验收结果。
- `GET /usage` 的 billing 仍为 not_connected。合成回归位于 `tests/provider.server.test.mjs` 的 T09 T12 用例。

## 跨项目收件箱

- `GET /tasks` 在任务和 `lastEventSeq` 的同一快照内附加 `inbox`。独立的 `GET /inbox` 返回相同字段，另附按卡片顺序排列的 `items`（完整任务）和 `lastEventSeq`。读取不会消耗提醒或改变任务。无新数据表。
- `cards[]` 按任务去重。使用 `id` 和 `version` 关联任务。按优先级排列的 `reasons[]` 包括 `approval`、`checks`、`interrupted`、`review`、`budget`。各类 `counts` 可重叠，待办总数取卡片数。`running` 包含排队、准备、运行、检查与停止中，等待审批另计。归档或已清理任务不计入待办或进行中。
- 卡片可含当前运行未过期的首个 `approval` 和请求数、最新 `reportId`、失败检查 `failure` 的程序与参数、状态、退出码及脱敏摘要、人工退回意见 `feedback`、准备失败状态 `preparation` 或运行错误 `error`。操作仍走原有任务、审批和验收接口。
- `budgets[]` 包含 `scope`（task/day/month）、`pct`（80 或 100）、`micros` 和 `cap`。时间与返工上限分别由 `timeout`、`retryLimit` 和 `autoLimit` 表明。`today` 包含服务本地日历日 `day`、已知费用合计 `micros`（微美元，没有金额时为 null）、未定价条数 `missing` 和是否含估算 `estimated`。费用按账本汇总，保留归档任务消耗。

## 项目准备命令

- `POST /projects/:id/preparation` 提交项目版本、commandId、`confirmed: true` 和有序 `steps`。每步包含 `program`、字符串数组 `args` 和毫秒 `timeout`。校验与自定义检查一致。返回新版本及 `project.preparation`，用空数组清除。保存不会执行。
- `POST /tasks/:id/prepare` 只接受任务版本、commandId 和 `preparation: {confirmed: true, projectVersion, ids}`。逐项按顺序匹配该项目保存的命令 ID，全量确认。拒绝直接传入程序、参数或目录。独立执行占一个并发名额，返回 `id`、`version`、`preparationId`。任务进入 `preparing`，成功回到草稿，不创建 Agent Run。独立准备使旧报告过期。
- `POST /tasks/:id/cancel-preparation` 提交任务版本、commandId 和当前 preparationId，停止独立准备。使用 `GET /tasks/:id` 查看最新 `task.preparation`。进度事件 `preparation.progress` 递增准备记录 revision，结束事件 `preparation.finished` 更新任务版本。失败、取消、超时或中断时未开始的步骤为 `skipped`。
- 可写首轮 `POST /tasks/:id/runs` 可附同样的 preparation 确认对象。省略则跳过。入队固定已确认的定义，执行前复核工作树，成功后才进入 Agent。准备过程绑定 runId，用原 Run 中断接口停止。禁止普通对话、只读、计划、返工或后续轮次附带准备请求。

## 项目任务工作目录

- `GET /tasks/:id/worktree` 核验任务目录和 Git 关联后返回 `worktree`、`active`。
- `GET /tasks/:id/cleanup` 预检返回 `version`、`worktree`、`taskBranch`、`risks`。进入 Git 检查后可返回 `branch`（基准分支）、`head`、`targetHead` 和 `stamp`。只有风险为空且有校验值时才允许展示确认操作。
- `POST /tasks/:id/cleanup` 只接受 `commandId`、`version`、`confirmed: true` 和上次预检的 `stamp`。服务重新核验已归档、无活动、版本、路径、分支、文件和占用情况。拒绝客户端指定删除路径。成功返回 `id`、`version`、`cleanedAt`，事件为 `worktree.cleaned`。状态变化需重新预检并确认。
- 已清理任务保留历史状态和报告，不再出现在 `GET /inbox`。允许修改标题、归档或恢复历史，不能重建目录或恢复执行。访问终端、工作目录、Diff、运行、检查、验收或再次清理时返回 `WORKTREE_CLEANED`。原命令幂等重试仍返回原结果。

## 普通对话

`POST /chats` 创建文本会话。请求包含 commandId、version（0）、goal、agent 以及已保存的 provider。可用 providerVersion 校验渠道版本，model 缺省时使用渠道默认模型。返回 task，mode 和 projectId 均为 `chat`。这是保留的用量分组，不在项目列表内。SQLite 中任务的项目外键为空。worktree、common、base 和 branch 为空字符串。

首轮和续聊复用 `POST /tasks/:id/runs`，读取历史使用 `GET /tasks?conversation=:id` 与 `GET /tasks/:id/conversation`。成功状态为 `answered`，不生成验收报告。运行、停止、归档、预算和用量按任务接口处理。Codex 的 options 如传入，须为只读和默认协作模式。拒绝检查、自动修复、文件变更、终端和验收接口，返回 PROJECT_REQUIRED。普通对话需要已保存的渠道，缺失时返回 CHAT_PROVIDER_REQUIRED。

`POST /tasks/:id/delete` 只删除已停止的普通对话（含已归档对话）。需传入 commandId、当前 version 和 confirmed 为 true。服务端在同一事务中清除会话、关联事件和可重放的正文，保留用量账本并写入不含正文的 task.deleted 事件。删除请求及该对话原来返回 task 的命令重放时返回 `{ deleted: id }`。未确认或尝试删除项目任务返回 INVALID_DELETE，活动中返回 TASK_BUSY。

## 项目与基准

`POST /projects` 需要 `trusted: true`、`version: 0` 和本地绝对路径 `root`。重复打开同一规范根目录会保留项目 ID 并递增版本。只读的 `GET /projects/:id/refs` 重新探测已注册仓库，返回含最新 `head`、`branch`、`dirty` 的 `project` 和按名称排序的本地分支短名数组 `branches`，不会递增版本。未注册的项目返回 404 `PROJECT_NOT_FOUND`。

`POST /projects/:id/tasks` 使用最新项目版本。可将 `base` 设为 `refs/heads/<分支名>` 或提交号，省略时使用 HEAD。版本过期返回 409 `STALE_VERSION`，无效基准返回 400 `INVALID_BASE`。成功后任务的 `base` 为解析出的提交哈希。此操作只创建草稿和独立工作目录，运行需要单独调用 `POST /tasks/:id/runs`。

## 项目检查、验收和调度

- `POST /projects/:id/checks` 使用最新项目 version，需提供 confirmed 为 true、内置检查 ID 数组 defaults、自定义定义数组 checks、人工条件字符串数组 criteria。每条定义仅含 program、args、timeout。程序支持 node、git、Windows 本地绝对 .exe 路径。参数为字符串数组，超时为 1000 至 3600000 毫秒，按秒设置。至多 8 条自定义定义，返回项目和基于定义内容的检查 ID。此接口只保存设置。
- `POST /projects/:id/tasks` 显式传递 checkIds 和 criteria，选择检查时需 confirmed。已有任务用 `POST /tasks/:id/settings` 修改，传当前任务 version 与 confirmed，自定义检查还需 projectVersion。历史任务保留已确认的定义副本。修改任务的条件或命令后旧报告失效，重跑时只使用任务上已选的定义。`POST /tasks/:id/checks` 拒绝传入程序与参数，并发已满时返回 CHECK_CAPACITY。
- 人工条件最多 20 条，每条最多 300 个字符。报告保存当时的 criteria。提交验收时 confirmedCriteria 是本报告从 0 起的已核验下标数组，不能重复或越界。通过时必须核验或明确豁免全部条件，否则返回 INCOMPLETE_REVIEW。退回允许部分确认，重验不继承勾选或豁免。
- `POST /tasks/:id/cancel-checks` 带 commandId 和当前 version，只在该任务处于 verifying 且控制器存在时受理。返回 stopping 阶段的 id 和 version，待子进程退出后再确认终态。无 Agent Run 时也支持。
- 报告 `checks` 保留执行结果、起止时间 at/end、证据路径及退出码。额外的 `omitted` 存放未取得执行结果的 `{spec, reason}`。无配置为 unconfigured，只读跳过已配置项为 skipped，取消为 cancelled，丢失服务为 interrupted。stopReason 标明取消、预算或时限。repairStop 可记录自动返工停止原因。旧报告可能缺少新增字段。
- `POST /tasks/:id/review` 仍要求 version、reportId、snapshotId、decision、reason。未填写验收意见时 reason 传空字符串，记录只包含决定和时间，豁免理由仍需单独填写。若 decision 为 accepted，可另附 `waiver: {criteria: [1], checks: ["node-test"], reason: "本次只验收中文日期"}`。criteria 是未勾选核验的人工条件下标，checks 是本报告中未通过及跳过的检查定义 ID。两个数组均必填，无对应项用空数组。必须明确列全例外，不能重复、越界或与核验项重叠。至少选择一项，单行理由 1–500 字符。非法豁免返回 INVALID_WAIVER。失败报告需明确豁免所有未通过项才能人工接受。取消、中断、已决或过期报告不可豁免。提交前重新验证代码快照，原检查结果不改写。
- `GET /health` 返回 scheduler（含 version、concurrency）。`POST /scheduler` 按 version 设置 concurrency（1–8，默认 2），调低不打断活动任务。任务 settings 的 autoRepair 接受 0–10，0 为关闭，repairLimit 保留上次启用值。
- `GET /usage` 默认只查询 Outman 账本。本机模式由用户选择合并后传 `logs=1`，手动刷新可追加 `rescan=1`。演示模式忽略两者。返回的 `logs` 包括文件数 files、异常项 bad、合并前去重后新增条数 added、已归属账本的排除条数 excluded 和扫描状态 scanning。这些均为全局扫描信息，不随明细筛选变化。扫描中可能只返回上次快照或本机账本，客户端需等扫描结束再导出。
- 外部行含 `external: true`、`provider: "external"`、`projectLabel`、脱敏的 runId 和以 log- 开头的 taskId。匹配到项目根目录或工作树时使用本机 projectId。外部行只读，不能当作可打开的任务。费用为未知，计入 missing，micros 仅合计已知金额。Windows CSV 的 origin 列按来源填 log 或 outman。
- 用量页初次加载与刷新使用 `GET /usage?view=summary`。返回 buckets 和可选的 logs，不返回 rows、原始时间、单次记录 ID 或 runId。按本地日期、小时、六项筛选维度、是否有用量分组，当前钟点按是否超过当前分钟拆分以计算同期比较。day 是从本地日历 1970-01-01 起算的天数。count 是记录数，priced 是有金额的记录数，cost 是已知微美元合计，estimated 表示包含非实付金额。客户端在汇总上完成日期和维度筛选。
- 点击查看记录后请求 `GET /usage?view=records&offset=0`，按新到旧返回最多 40 条 rows 和布尔值 more。导出使用 `view=export` 获取全部匹配行。两者支持 firstDay / lastDay（含首尾日）、agent、projectId、taskId、provider、model、repair（1 返工、0 非返工、external 外部记录）。日志开关与汇总一致。未传 view 的既有账本和预算接口保持原格式。
- `GET /usage?taskId=…` 对已有任务返回 sharedLimits，包含已配置的项目日上限 day 和账户月上限 month。两者用整数微美元，和任务上限一起通过预算接口设置。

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

`GET /tasks?conversation=<taskId>` 的 `runUsage` 按 runId 汇总该任务的账本记录。每项含 `units`（input、output、read、write）、整数微美元 `micros` 和布尔值 `estimated`。有任一条记录缺用量或金额时，对应字段为 null。仅全部记录均有实际账单时标为实付。没有记录的轮次不生成条目。Windows 客户端不再在会话逐轮显示消耗，统一通过用量页查询。

## 模型服务商目录

`GET /catalog` 返回只读的 `{source, catalogs}`。source 为 database（后台导出的本机公开快照）或 builtin（无快照时的内置目录）。每项包含 id、name、baseURL、category、description、badge、icon、enabled、sort、version。只返回启用项，按 official、partner、common、coding 分组，再按 sort 和 id 排序。有效空快照不回退。

后台增改、停用及同步见 [数据库说明](../../docs/DATABASE.md)。本机接口不接受目录写请求。目录不包含凭据或协议承诺，选择后需单独创建个人渠道。

## Agent 渠道

`PUT /providers/:id` 接受 `commandId`、`version`、`name`、`model`、`protocol`、`protocols` 和 `base`。`protocol` 是默认接口，协议为 `anthropic`（Claude Code）或 `responses`（Codex）。可选 `protocols` 是该服务商支持的一个或两个接口协议，省略时沿用单协议旧格式。默认接口必须在支持列表中。首次创建传版本 0，编辑传当前版本。服务地址允许 HTTPS 和本机 `http://127.0.0.1`，不接受用户信息、查询或片段。密钥由原生端单独管理，不进入该请求。

通过目录卡片新建渠道时可附带 `catalogId`。服务端检查当前启用的目录项及完整地址。普通导入省略该字段。改名保留关联，更改地址后解除。旧配置不会因地址相同自动关联。

可选的 `models` 是最多 500 项的模型 ID 建议列表。保存后按原顺序去重。已有渠道允许单独发送 `commandId`、`version`、`models` 刷新建议，保持版本与任务绑定不变。模型 ID 长度为 1 至 100，允许 ASCII 字母、数字及 `._-/:@+`，拒绝以 `-` 或 `sk-` 开头。模型列表不代表密钥权限。

`POST /projects/:id/tasks` 选择 `provider` 时可附带 `model`，省略则采用渠道默认模型。任务保存当前模型和渠道版本，运行记录的 `route` 快照用于历史显示和用量归属。旧任务缺少模型时沿用原渠道默认值。默认 CLI 认证由 CLI 选择模型。渠道可在没有默认模型、没有查询列表时保存，`model` 可为空或省略。发起任务时必须有默认模型或显式指定模型。可附带 `providerVersion`，若编辑过渠道且版本不匹配，返回 409 `STALE_VERSION`。非法组合返回 400 `INVALID_MODEL`。运行失败时可从 `runs[].error` 读取稳定错误码，服务商返回的原始错误内容不写入该字段。

可选 options 的地址字段为 anthropic、chat、responses、gemini、balanceUrl、quotaUrl，非空地址须与 base 同源。auth 支持 auto、bearer、apikey、google、none。balance 支持 off、auto、sub2api、newapi。currency 支持 auto、USD、CNY、EUR。quota 支持 off 和 v1，启用时必填 quotaUrl。headerNames 是英文逗号分隔的请求头名称，最多 8 个。拒绝未知字段和保留请求头。请求头值不得通过此 API 传入。

`POST /tasks/:id/runs` 可在续聊时附带 `route: {provider, providerVersion, model}`。省略时沿用任务设置。运行时按 Agent 选择服务商声明的 Anthropic 或 Responses 接口，未声明支持的接口返回 `CHANNEL_UNAVAILABLE`。旧版本只允许原绑定继续用。切换渠道或渠道版本时需显式附带 `route.confirmChannel: true`，普通对话带上消息历史，项目使用原工作树并新建 CLI 线程。已设置价格时变更模型或渠道还需 `route.confirmPrice: true` 确认沿用单价。未确认分别返回 CONFIRM_CHANNEL 或 CONFIRM_PRICE。随入队原子提交，演示和修复请求不可指定 route。旧运行在首次切换时补存旧设置。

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
