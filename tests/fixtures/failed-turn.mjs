// Seed a local history without running an agent or contacting the provider.
import { mkdirSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { register } from "./projects.mjs";
import { start } from "./service.mjs";
import { Store, now } from "../../packages/storage/src/index.ts";
import { empty, record } from "../../packages/core/src/cost.ts";

const id = process.argv[2];
if (!/^[a-f0-9]{32}$/.test(id)) throw Error("Invalid UI test id");
const dir = join(tmpdir(), "AW-UI-" + id);
mkdirSync(dir);
const { api, stop } = await start({ after() {} }, dir, false);
let task;
try {
  const project = await register(api, dir, "示例项目");
  await api(
    "providers/local",
    {
      name: "本地示例",
      base: "http://127.0.0.1:8111/v1",
      protocol: "responses",
      model: "sample-default",
      models: ["gpt-6.3-astra", "sample-default"],
      options: { auth: "none" },
      version: 0,
    },
    200,
    "PUT",
  );
  ({ task } = await api("projects/" + project.id + "/tasks", {
    version: project.version,
    goal: "检查项目结构",
    provider: "local",
    agent: "codex",
    model: "sample-model",
    checkIds: [],
  }));
} finally {
  await stop();
}
const db = new Store(join(dir, "workspace.sqlite"));
try {
  const at = now();
  const run = { at, end: at, repair: false };
  task.status = "failed";
  task.runs = [
    { ...run, id: "first", message: task.goal, status: "needs_review" },
    {
      ...run,
      id: "last",
      message: "列出建议补充的测试",
      status: "failed",
      error: "MODEL_UNAVAILABLE",
      options: {
        permissionMode: "read-only",
        collaborationMode: "plan",
        fastMode: true,
      },
    },
  ];
  db.save("tasks", task);
  db.event(task, "first", "run.output", { text: "已检查项目结构。" });
  db.event(task, "last", "run.failed", {});
  const ledger = empty();
  record(ledger, {
    id: "example",
    taskId: task.id,
    projectId: task.projectId,
    runId: "first",
    agent: "codex",
    provider: "local",
    model: task.model,
    repair: false,
    at,
    units: { input: 210, read: 25, write: 0, output: 41 },
    paid: 1200,
  });
  db.save("settings", { id: "cost", days: {}, ledger });
} finally {
  db.db.close();
}
