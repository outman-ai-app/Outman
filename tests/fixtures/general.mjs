import { tmpdir } from "node:os";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { start } from "./service.mjs";
import { draft, register } from "./projects.mjs";
import { Store } from "../../packages/storage/src/index.ts";
import assert from "node:assert/strict";

const [, , id, mode] = process.argv;
assert.match(id, /^[a-f0-9]{32}$/);
const dir = join(tmpdir(), "AW-UI-" + id);
if (!mode) {
  mkdirSync(dir);
  const { api, stop } = await start({ after() {} }, dir, false);
  try {
    const p = await register(api, dir, "设置示例");
    for (const goal of ["开发", "说明"]) await draft(api, p, goal);
    const db = new Store(join(dir, "workspace.sqlite"));
    try {
      const tasks = db.list("tasks");
      const first = tasks.find(t => t.title === "开发");
      const second = tasks.find(t => t.title === "说明");
      assert.ok(first && second);
      writeFileSync(join(dir, "window.json"), JSON.stringify({ version: 1, restoreSessions: true,
        projectId: first.projectId, taskId: first.id, pinnedId: second.id, closeAction: "auto",
        notifyBudget: true }));
  } finally { db.db.close(); }
  } finally {
    await stop();
  }
} else {
  const db = new Store(join(dir, "workspace.sqlite"));
  const file = join(dir, "window.json");
  const prefs = JSON.parse(readFileSync(file, "utf8"));
  try {
    const task = db.list("tasks").find(t => t.title === "开发");
    task.status = mode === "approval" ? "waiting_approval" : "running";
    const run = { id: "run-" + mode, at: new Date().toISOString(), status: task.status,
      repair: false, message: "do not replay" };
    task.runs = [run];
    task.approvals = mode === "approval" ? [{ id: "blocked", runId: run.id, summary: "do not replay", expires: 1 }] : [];
    db.save("tasks", task);
    Object.assign(prefs, { build: "prior-build", projectId: task.projectId, taskId: task.id,
      runningId: run.id, restoreSessions: true, continueOnUpdate: mode !== "disabled",
      notifyBudget: mode === "notifications-disabled" ? false : true });
    writeFileSync(file, JSON.stringify(prefs));
  } finally {
    db.db.close();
  }
}
