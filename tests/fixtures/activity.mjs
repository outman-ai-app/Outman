import { join } from "node:path";
import { tmpdir } from "node:os";
import { mkdirSync, writeFileSync } from "node:fs";
import { start } from "./service.mjs";
import { register, draft } from "./projects.mjs";
import { Store, now } from "../../packages/storage/src/index.ts";
import { snapshot } from "../../packages/core/src/git.ts";

const id = process.argv[2];
if (!/^[a-f0-9]{32}$/.test(id)) throw Error("Invalid test id");
const dir = join(tmpdir(), "AW-UI-" + id);
mkdirSync(dir);
const app = await start({ after() {} }, dir, false);
let task;
try {
  const project = await register(app.api, dir, "示例项目");
  ({ task } = await draft(app.api, project, "梳理项目结构和启动入口"));
} finally {
  await app.stop();
}
const first = await snapshot(task, task.specs);
writeFileSync(join(task.worktree, "api.ts"), 'export type Status = "ready";\n');
writeFileSync(join(task.worktree, "index.ts"), 'export type { Status } from "./api";\n');
const second = await snapshot(task, task.specs);
const db = new Store(join(dir, "workspace.sqlite"));
try {
  const at = now();
  task.status = "needs_review";
  task.runs = [task.goal, "检查接口和类型定义"].map((message, i) => ({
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
  db.save("tasks", task);
  db.transaction(() => {
    const say = (runId, text) => db.event(task, runId, "run.output", { text });
    say("run0", "入口位于 main.cpp，界面使用 WinUI 3。");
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
