# PostgreSQL 服务商目录

后台仅存储公开目录，Windows 端不接触 PostgreSQL 账号。任务、历史和个人渠道继续使用本机 SQLite。服务商 API Key 由 Windows 凭据管理器保管，无法持久化时只留在当前会话。

## 本机用量来源

SQLite 继续保留 Outman 账本。选择「日志 + Outman」时，外部统计只在本机服务内存中合并，不写入账本、历史或 PostgreSQL。切换来源的偏好保存在客户端 window.json。关闭服务后释放扫描缓存。手动导出 CSV 会把当前筛选的用量明细写入用户选择的文件。

本机 settings 的 cost 账本可带 providerVersion、requestHash、billHash 和 reconciledAt。请求与账单行仅保留按渠道版本计算的 SHA-256 摘要，原始标识不另存。对账保留 at、price、estimate，在同一行写 paid。可选字段兼容旧账本，无需迁移。未接入服务商后台，合成记录仅在临时测试库生成。

## 本机任务数据

检查运行期间，任务 JSON 中的 `pendingReport` 暂存已完成命令的证据及其余检查定义。每条命令启动前、最后一条完成后写入恢复信息，保持停止操作使用的任务版本。正常结束时移除临时信息并写入正式报告。服务意外退出重启后，保留已有证据，其余命令标记为结果未知，不自动补跑。尚未取得初始快照时没有可恢复的检查证据。

报告可附 `omitted`、`stopReason`、`repairStop` 及 `waiver`。人工豁免理由与原始检查结果分开保存，只对该份报告生效。均为可选字段，无需 SQLite 或 PostgreSQL 表结构变更。

项目 JSON 中的 `preparation` 是有序命令列表。首轮入队时 `run.setup` 固定已确认的命令，开始后转入任务的 `preparation`。任务仅保留最近一次准备的详细信息，包括执行 ID、可选 runId、起止时间、步骤、退出码、耗时、状态和有限长度的脱敏输出。进度单独计数，避免频繁输出使停止操作的任务版本失效。重启将仍在运行的步骤标为中断，后续步骤标为未执行，不自动重放。原有项目未设置时按空列表读取，无需修改表结构或 PostgreSQL。

项目任务的 JSON 增加 `baseRef`、`baseBranch` 和 `treeIdentity`。后者记录工作目录和 Git 管理目录的设备、文件标识及创建时间摘要。旧记录没有该摘要时仍核验路径、登记和分支。清理成功写入 `cleanedAt`，保留原执行状态、报告、分支名及历史路径。只读标志优先于待验收等历史状态。

确认清理后，服务在调用 Git 前将操作意图写入 SQLite 的 `settings`，键为 `cleanup/<taskId>`。正常结束在同一事务中更新任务版本、记录事件和幂等结果、移除意图。启动时，只在任务仍已归档、版本匹配且工作目录和 Git 管理目录都可确认不存在时补记结果。其余情况移除意图，不重试删除。无 PostgreSQL 变动。

检查、调度和验收继续保存在本机 SQLite 的 JSON 记录内，不需要修改 PostgreSQL 目录。项目文档的 `checks`、`defaults` 和 `criteria` 保存检查定义、默认选择和人工条件。任务保存独立的 `specs` 和 `criteria`，报告的 `confirmedCriteria` 记录本次确认的条件下标。项目模板变化不会重写历史任务。任务的 `autoRepair` 为当前自动返工上限，关闭时保留曾设置的 `repairLimit`。

`settings` 中 `id = scheduler` 的文档记录并发上限和版本。未设置时按版本 0、并发 2 处理。旧项目和报告缺少新增的条件数组时按空数组读取。

## 首次配置

从项目根目录运行。若 `.env.catalog.local` 不存在，复制 [空模板](../config/catalog.env.example) 到该路径。Git 忽略此文件，桌面构建不包含它。此文件为本机明文，请限制文件读取权限，勿将其放入共享目录。密码含空格或 # 时请用一对引号包裹。

- 填写 `CATALOG_DB_HOST`、`CATALOG_DB_PORT`、`CATALOG_DB_USER` 和 `CATALOG_DB_PASSWORD`。默认库名为 `outman`。
- 默认使用 `verify-full` 校验 PostgreSQL 证书和主机名。私有 CA 可在 `CATALOG_DB_CA_FILE` 填写 PEM 绝对路径。仅对本地回环地址 127.0.0.1 或 ::1 允许 `disable`，远程测试库可通过本机安全隧道连接。
- `pnpm catalog:check` 仅检查配置格式。账号密码不要放进命令行。
- `pnpm catalog:init` 连接维护库 postgres，检查同名库的所有者。仅在缺少 outman 时执行 [独立建库 SQL](../database/000_create_database.sql)，此步骤需要 CREATEDB。接下来连接 outman，执行 [独立建表及种子 SQL](../database/001_model_providers.sql)，核对 CodeProxy 后同步本机。建库独立于建表事务，后续失败可以重试。
- 已有指定业务库可以直接运行 `pnpm catalog:migrate`，需要目标库 public 模式的建表权限以及表的 SELECT、INSERT 权限。首次升级旧表时会执行[官方渠道迁移](../database/002_official_channels.sql)，需要表所有者权限和 UPDATE 权限。迁移扩展分类约束，仅将原始地址、版本 1 且分类仍为 common 的 codeproxy 改为 official 并递增版本。已修改的记录保留原分类。后续初始化只补缺失的 codeproxy。日常同步仅需 SELECT，日常维护另需 INSERT、UPDATE。

## 后台维护

运行 `pnpm catalog:list` 查看所有公开条目及当前版本。将一条完整记录存为本机 JSON 文件，使用 `pnpm catalog:save 文件路径` 新增或保存。新增传 version 0，修改传读取到的当前版本，冲突后应重新读取。停用时将 enabled 设为 false。禁止在任何公开字段中放置凭据。

```json
{
  "id": "codeproxy",
  "name": "CodeProxy",
  "baseURL": "https://codeproxy.dev/v1",
  "category": "official",
  "description": "",
  "badge": "",
  "icon": "CP",
  "enabled": true,
  "sort": 10,
  "version": 1
}
```

分类为 official（Outman 官方渠道）、partner（合作伙伴）、common（常用）、coding（编程套餐）。服务商按组内 sort 升序排列，同序按 id 排列。icon 为短文本。description 显示在名称下方，badge 显示在右上角。两个字段分别优先采用后台提供的内容。仅当 id 和地址均匹配内置 CodeProxy 时，空字段才采用[官网](https://codeproxy.dev/)介绍的多模型接入和按量付费文案。其他条目默认显示接口域名及一键预填提示。地址必须为 HTTPS，不接受账号、查询参数或片段。目录最多 500 条。

## 同步与使用

运行 `pnpm catalog:sync`，将启用记录写入当前 Windows 用户的 `%LOCALAPPDATA%\AgentWorkspace\providers.v1.json`。使用临时文件原子替换，校验失败会保留旧目录。在「设置 → 模型服务商」点击「刷新目录」即可重新读取。其他电脑需单独分发这份公开快照，不要分发数据库配置。本版没有远程自动推送或网页管理台。

本机 Nitro 通过 `GET /api/v1/catalog` 返回只读目录。没有快照时读取 [SQLite 初始目录](../packages/storage/src/migrations/001_model_catalog.sql)。读取旧快照时，满足上述原始条件的 CodeProxy 会显示在官方渠道，不回写快照或数据库。有效空快照表示全部下架。快照损坏时显示刷新提示，可继续手动配置渠道。

目录用于预填公开地址。CodeProxy 预设为 Codex Responses。服务商可声明 Anthropic 和 Responses 中的一种或两种个人渠道接口，任务按所选 Agent 使用对应接口。协议端点可通过本机渠道高级选项分别指定。CodeProxy 是否能为 Claude Code 提供 Anthropic Messages 兼容接口，仍需按实际渠道设置验证。个人渠道的高级选项写入本机 providers 文档，额外请求头只保存名称。密钥及请求头值由原生端保管。详见[配置说明](../README.md#添加服务商)。

## 本机定时计划

Windows 客户端将定时计划和逐项的本地触发标记保存在用户数据目录的 drafts.json 中，旧的版本 1 结构继续兼容。服务端不维护计划计时器。到点创建任务时，首轮运行的 runs.schedule 保存计划 ID、权限范围、网络、派生子会话、额外参考目录、超时和保留数量快照。计划策略字段是任务 JSON 的可选字段，旧任务不需要数据库迁移。保留策略只归档满足安全条件的历史任务，不删除其 SQLite 记录、工作目录或证据。
