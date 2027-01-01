import { join } from "node:path";
import { tmpdir } from "node:os";
import { mkdirSync, writeFileSync } from "node:fs";
import { start } from "./service.mjs";
import { register, draft } from "./projects.mjs";
import { Store, now } from "../../packages/storage/src/index.ts";
import { snapshot } from "../../packages/core/src/git.ts";

const id = process.argv[2];
if (!/^[a-f0-9]{32}$/.test(id)) throw Error("Invalid test id");
const stress = process.argv[3] === "--stress";
const stressTurns = stress ? Number(process.argv[4] ?? 400) : 0;
const stressChars = stress ? Number(process.argv[5] ?? 2048) : 0;
if (
  stress &&
  (!Number.isInteger(stressTurns) || stressTurns < 2 || stressTurns > 2000 ||
    !Number.isInteger(stressChars) || stressChars < 64 || stressChars > 8192)
)
  throw Error("Stress mode expects 2–2,000 turns and 64–8,192 reply characters");
const dir = join(tmpdir(), "AW-UI-" + id);
mkdirSync(dir);
const app = await start({ after() {} }, dir, false);
let task;
try {
  const project = await register(app.api, dir, "示例项目");
  if (process.argv[3] === "--history") {
    await draft(app.api, project, "对照任务甲");
    await draft(app.api, project, "对照任务乙");
  }
  ({ task } = await draft(app.api, project, "梳理项目结构和启动入口"));
} finally {
  await app.stop();
}
const diffMode = process.argv[3] === "--diff";
if (diffMode) writeFileSync(join(task.worktree, "已撤回.md"), "old");
const first = await snapshot(task, task.specs);
if (diffMode) {
  const { unlinkSync } = await import("node:fs");
  unlinkSync(join(task.worktree, "已撤回.md"));
  writeFileSync(join(task.worktree, "00长文.txt"),
    "x".repeat(1800) + "\n" + Array.from({length: 181}, (_, i) => "正文行" + (i+1)).join("\n"));
  for (let i = 1; i <= 41; i++)
    writeFileSync(join(task.worktree, String(i).padStart(2, "0") + ".txt"), "示例 " + i);
  writeFileSync(join(task.worktree, "42图片.bin"), Buffer.from([0, 1]));
  writeFileSync(join(task.worktree, "large.txt"), "大".repeat(130000) + "\n长行之后");
  writeFileSync(join(task.worktree, "末尾.md"), "最后一个文件");
}
writeFileSync(join(task.worktree, "api.ts"), 'export type Status = "ready";\n');
writeFileSync(
  join(task.worktree, "index.ts"),
  'export type { Status } from "./api";\n',
);
const second = await snapshot(task, task.specs);
const db = new Store(join(dir, "workspace.sqlite"));
try {
  const at = now();
  task.status = "needs_review";
  const messages = stress
    ? Array.from({ length: stressTurns }, (_, i) => `合成长会话问题 ${i + 1}`)
    : [task.goal, "检查接口和类型定义"];
  task.runs = messages.map((message, i) => ({
    id: "run" + i,
    message,
    repair: false,
    status: "needs_review",
    at,
    end: at,
  }));
  task.reports = task.runs.map((run, i) => ({
    id: "report" + i,
    runId: run.id,
    at,
    snapshotId: (i ? second : first).snapshotId,
    head: (i ? second : first).head,
    files: (i ? second : first).files,
    checks: [],
    result: "unconfigured",
    stale: false,
    ...(i === 0 ? { review: "accepted · " + at + " · 已核对入口" } : {}),
  }));
  if (process.argv[3] === "--review") {
    task.runs[1].message =
      "请检查接口和类型定义，梳理从请求入口到本地数据存储的完整调用链，确认网络中断时能否恢复尚未保存的内容。" +
      "\n\n一、请求和响应\n记录本地服务收到请求时使用的任务编号，检查切换任务后返回的事件是否还会写到当前会话。核对首次执行和继续对话的输入参数，标出两条路径的差异。" +
      "\n\n二、断线和重试\n在消息输出到一半时断开连接。重新连接后确认已显示的消息没有重复，正在编辑的内容和光标位置保持不变。连续重试两次，检查用量统计是否重复记账。" +
      "\n\n三、项目切换\n在两个不同项目里分别打开任务。让其中一个等待人工审批，切换到另一个项目并继续输入，确认审批按钮、草稿和文件变更都只对应各自任务。" +
      "\n\n四、验收记录\n检查旧报告能否定位到原回复，尤其要留意返工后重新检查的情况。修改文件后应提示重新检查，并保留改动之前的验收记录。" +
      "\n\n五、交付内容\n给出涉及的文件、已有测试结果及未覆盖的情况。分别说明每一项验证的操作步骤、预期结果和实际结果。请将仍需要人工确认的部分单独列出。" +
      "\n验收要求结束。";
    task.reports.splice(1, 0, {
      ...task.reports[1],
      id: "returned",
      files: [],
      review:
        "rejected · " +
        at +
        " · 请补充断线恢复的测试，尤其要验证输入草稿和未提交的本地修改仍然保留。需要覆盖连续重试、取消请求和切换项目。",
    });
    task.reports[2].criteria = ["恢复草稿", "切换项目", "保留本地文件"];
  }
  task.approvals = [
    {
      id: "nodecheck",
      native: "example",
      runId: "run0",
      expires: 1,
      decision: "allow",
      summary: JSON.stringify({
        method: "item/commandExecution/requestApproval",
        command:
          "\"C:\\Program Files\\PowerShell\\7\\pwsh.exe\" -Command 'node --test shipping.test.mjs'",
        reason: "Run outside the sandbox to start a test worker. " + "长审批说明。".repeat(420) + "审批末尾标记",
      }),
    },
  ];
  db.save("tasks", task);
  db.transaction(() => {
    const say = (runId, text) => db.event(task, runId, "run.output", { text });
    if (stress) {
      const unit = "合成回复内容，用于测量长会话渲染和历史分页的资源占用。";
      for (let i = 0; i < stressTurns; i++)
        say("run" + i, `合成回复 ${i + 1} · ` + unit.repeat(Math.ceil(stressChars / unit.length)).slice(0, stressChars));
      return;
    }
    say("run0", "入口位于 main.cpp，界面使用 WinUI 3。");
    db.event(task, "run0", "approval.created", task.approvals[0]);
    const event = (itemId, phase, text, fields = {}) =>
      db.event(task, "run1", "run.activity", {
        name: "commandExecution",
        itemId,
        phase,
        text,
        ...fields,
      });
    for (let i = 0; i < 2; i++) {
      event("cmd" + i, "start");
      for (let j = 0; j < (i === 0 ? 137 : 173); j++)
        event(
          "cmd" + i,
          "output",
          "line " + (j + 1) + "  " + "x".repeat(j === 0 ? 120 : 5) + "\n",
        );
      event("cmd" + i, "end");
    }
    event("edit", "end", undefined, { name: "fileChange", files: [1, 2] });
    say("run1", "已检查接口与类型定义，下面核对返回值。");
    event("last", "end", undefined, { failed: true });
    say("run1", "最后一条命令没有成功，请检查本地配置。");
  });
} finally {
  db.db.close();
}
