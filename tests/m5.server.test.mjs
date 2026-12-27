import { test } from "node:test";
import assert from "node:assert/strict";
import { temp, start } from "./fixtures/service.mjs";
import { execute } from "../packages/adapters/src/index.ts";
import { canRepair, repairMessage } from "../packages/core/src/review.ts";
import { writeFileSync } from "node:fs";
import { join } from "node:path";
test("T13 success, nonzero, missing, timeout and cancel", async (t) => {
  const cwd = temp(t);
  for (const [args, status] of [
    [["--version"], "passed"],
    [["-e", "process.exit(3)"], "failed"],
    [["-e", "setInterval(()=>{},100)"], "timeout"],
  ])
    assert.equal(
      (await execute(cwd, process.execPath, args, 500)).status,
      status,
    );
  assert.equal(
    (await execute(cwd, "no-such-workspace-application.exe", [])).status,
    "missing",
  );
  const c = new AbortController();
  setTimeout(() => c.abort(), 100);
  assert.equal(
    (
      await execute(
        cwd,
        process.execPath,
        ["-e", "setInterval(()=>{},100)"],
        5000,
        c.signal,
      )
    ).status,
    "cancelled",
  );
});
test("T14 T15 automatic repair, stale snapshot, recheck and approval", async (t) => {
  const { api, until } = await start(t, temp(t));
  const { project: p } = await api("projects", { trusted: true, version: 0 });
  let { task: a } = await api("projects/" + p.id + "/tasks", {
    version: p.version,
    goal: "billing",
  });
  const path = "tasks/" + a.id + "/";
  a = (await api(path + "settings", { version: a.version, autoRepair: 2 }))
    .task;
  await api(path + "runs", { version: a.version });
  a = await until(a.id, "needs_review");
  assert.equal(a.runs.length, 2);
  assert.equal(a.reports[0].result, "failed");
  assert.equal(a.goal, "billing");
  assert.equal((await api("usage")).micros, 850000);
  const review = (task) => ({
    version: task.version,
    reportId: task.reports.at(-1).id,
    snapshotId: task.reports.at(-1).snapshotId,
    decision: "accepted",
    reason: "人工验证",
  });
  writeFileSync(join(a.worktree, "untracked.txt"), "change");
  await api(path + "review", review(a), 409);
  const stale = await api(path + "report");
  assert.ok(stale.reports.at(-1).stale);
  await api(path + "checks", { version: stale.task.version });
  a = await until(a.id, "needs_review");
  a = (await api(path + "review", review(a))).task;
  assert.equal(a.status, "accepted");
  const report = await api(path + "export");
  assert.ok(report.markdown.includes(a.reports.at(-1).snapshotId));
  assert.ok(!report.markdown.includes(a.worktree));
  writeFileSync(join(a.worktree, "README.md"), "unstaged");
  assert.ok((await api(path + "report")).reports.at(-1).stale);
  a = (await api(path + "report")).task;
  const changed = await api(path + "settings", {
    version: a.version,
    confirmed: true,
    checkIds: [],
  });
  assert.ok(changed.task.reports.every((r) => r.stale));
  await api(path + "checks", { version: changed.task.version });
  a = await until(a.id, "needs_review");
  assert.equal(a.reports.at(-1).result, "unconfigured");
  const returned = (
    await api(path + "review", {
      ...review(a),
      decision: "rejected",
      reason: "补充测试 · token=private-placeholder",
    })
  ).task;
  assert.equal(returned.status, "check_failed");
  assert.equal(returned.runs.length, a.runs.length);
  assert.match(repairMessage(returned), /补充测试/);
  for (const review of [
    "rejected · date",
    "rejected · date · 未填写意见",
    "rejected · date · No notes added",
  ])
    assert.doesNotMatch(
      repairMessage({ ...returned, reports: [{ review, checks: [] }] }),
      /人工退回意见/,
    );
  assert.doesNotMatch(JSON.stringify(returned), /private-placeholder/);
  const fail = a.reports[0];
  assert.equal(canRepair({ ...a, reports: [fail, fail] }, false), false);
  assert.equal(canRepair({ ...a, reports: [fail] }, true), false);
  const eligible = {
    ...a,
    autoRepair: 1,
    runs: [{ id: "first", repair: false }],
    reports: [
      { ...fail, stale: false, result: "passed", snapshotId: "before" },
      { ...fail, stale: false, result: "failed", snapshotId: "after" },
    ],
  };
  assert.equal(canRepair(eligible, false), true);
  assert.equal(
    canRepair(
      { ...eligible, reports: [{ ...eligible.reports[1], stale: true }] },
      false,
    ),
    false,
  );
  assert.equal(
    canRepair(
      { ...eligible, runs: [...eligible.runs, { id: "repair", repair: true }] },
      false,
    ),
    false,
  );
  assert.equal(
    canRepair(
      { ...eligible, reports: [{ ...fail, result: "unconfigured" }] },
      false,
    ),
    false,
  );
});
