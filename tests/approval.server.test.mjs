import { test } from "node:test";
import assert from "node:assert/strict";
import { temp, start } from "./fixtures/service.mjs";
import { existsSync } from "node:fs";
import { join } from "node:path";
test("T05 T07 scoped approvals, double click, queue cancellation and two isolated streams", async (t) => {
  const { api, until } = await start(t, temp(t));
  const { project: p } = await api("projects", { trusted: true, version: 0 });
  const tasks = [];
  for (const goal of ["A", "B", "C"]) {
    const { task } = await api("projects/" + p.id + "/tasks", {
      mode: "copy",
      goal,
      version: p.version,
    });
    tasks.push(task);
    await api("tasks/" + task.id + "/runs", { version: task.version });
  }
  const [a, b, c] = await Promise.all(
    tasks.map((x, i) => until(x.id, i === 2 ? "queued" : "waiting_approval")),
  );
  const decision = (t, decision) => ({
    decision,
    taskId: t.id,
    runId: t.runs[0].id,
    native: "copy",
    version: t.version,
  });
  const path = (t) => "approvals/" + t.approvals[0].id + "/decision";
  await api("runs/" + c.runs[0].id + "/interrupt", {
    taskId: c.id,
    version: c.version,
  });
  await api(path(a), decision(b, "allow"), 400);
  await api(path(a), decision(a, "deny"));
  await api(path(a), decision(a, "allow"), 400);
  await api(path(b), decision(b, "allow"));
  await until(a.id, "needs_review");
  await until(b.id, "needs_review");
  for (const task of [a, b]) {
    const { items } = await api("tasks/" + task.id + "/conversation");
    const approval = items.find((e) => e.type === "approval.created");
    assert.equal(approval.approvalId, task.approvals[0].id);
    assert.equal(approval.runId, task.runs[0].id);
    assert.equal(approval.native, undefined);
  }
  assert.equal(existsSync(join(a.worktree, "messages.md")), false);
  assert.equal(existsSync(join(b.worktree, "messages.md")), true);
  assert.equal((await api("tasks/" + c.id)).task.status, "cancelled");
  assert.equal(existsSync(join(c.worktree, "messages.md")), false);
});
