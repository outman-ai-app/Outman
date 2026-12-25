import test from "node:test";
import assert from "node:assert/strict";
import { start, temp } from "./fixtures/service.mjs";
import { register } from "./fixtures/projects.mjs";

test("T13 T14 project checks persist, pin commands and require per-item manual review", async (t) => {
  const dir = temp(t);
  const s = await start(t, dir, false);
  const p = await register(s.api, dir, "中文 A");
  const other = await register(s.api, dir, "中文 B");
  const route = "projects/" + p.id + "/checks";
  const check = {
    program: "node",
    args: ["-e", "console.log(process.argv[1])", "中文 file & two"],
    timeout: 5000,
  };
  const criteria = ["中文提示正确", "按钮可用"];
  const body = {
    version: p.version,
    confirmed: true,
    checks: [check],
    defaults: ["git-status"],
    criteria,
  };
  for (const fields of [
    { confirmed: false },
    { criteria: ["x", " x "] },
    { checks: [check, check] },
    ...[
      { args: "--version" },
      { program: "..\\bad.exe" },
      { timeout: 0 },
      { timeout: 1050 },
      { args: ["token=temporary"] },
      { shell: true },
    ].map((invalid) => ({ checks: [{ ...check, ...invalid }] })),
  ]) {
    await s.api(route, { ...body, ...fields }, 400);
  }
  const saved = (await s.api(route, body)).project;
  await s.api(route, body, 409);
  const checkIds = [...saved.defaults, saved.checks[0].id];
  const input = {
    goal: "验收",
    version: saved.version,
    agent: "codex",
    checkIds,
    criteria,
    confirmed: true,
  };
  await s.api(
    "projects/" + other.id + "/tasks",
    { ...input, version: other.version },
    400,
  );
  await s.api(
    "projects/" + p.id + "/tasks",
    { ...input, confirmed: false },
    400,
  );
  const { task } = await s.api("projects/" + p.id + "/tasks", input);
  const path = "tasks/" + task.id + "/";
  await s.api(
    path + "checks",
    { version: task.version, program: "node", args: [] },
    400,
  );
  await s.stop();
  const { api, until } = await start(t, dir, false);
  const restored = (
    await api("projects", { version: 0, root: p.root, trusted: true })
  ).project;
  assert.deepEqual(restored.checks, saved.checks);
  assert.deepEqual(restored.criteria, criteria);
  const updated = (
    await api(route, {
      ...body,
      version: restored.version,
      checks: [{ ...check, args: ["--version"] }],
    })
  ).project;
  await api(path + "checks", { version: task.version });
  let a = await until(task.id, "needs_review");
  const report = a.reports.at(-1);
  assert.deepEqual(
    report.checks.map((c) => c.status),
    ["passed", "passed"],
  );
  assert.equal(report.checks[1].output.trim(), "中文 file & two");
  assert.equal(report.checks[1].spec.timeout, 5000);
  assert.match((await api(path + "export")).markdown, /未验证 · 中文提示正确/);
  const review = {
    version: a.version,
    reportId: report.id,
    snapshotId: report.snapshotId,
    decision: "accepted",
    reason: "已检查",
  };
  for (const confirmedCriteria of [
    undefined,
    [0],
    [0, 0],
    [1, 2],
    ["0", "1"],
  ]) {
    await api(path + "review", { ...review, confirmedCriteria }, 400);
  }
  a = (await api(path + "review", { ...review, confirmedCriteria: [1, 0] }))
    .task;
  assert.match((await api(path + "export")).markdown, /已核验 · 按钮可用/);
  const settings = {
    version: a.version,
    confirmed: true,
    criteria: ["检查新版"],
  };
  await api(
    path + "settings",
    { ...settings, checkIds, projectVersion: saved.version },
    409,
  );
  await api(
    path + "settings",
    { ...settings, checkIds, projectVersion: updated.version },
    400,
  );
  a = (await api(path + "settings", settings)).task;
  assert.ok(a.reports[0].stale);
  assert.deepEqual(a.reports[0].criteria, criteria);
  await api(path + "checks", { version: a.version });
  a = await until(task.id, "needs_review");
  const next = a.reports.at(-1);
  assert.notEqual(next.snapshotId, report.snapshotId);
  assert.equal(next.confirmedCriteria, undefined);
  assert.deepEqual(next.criteria, settings.criteria);
  await api(path + "review", {
    ...review,
    version: a.version,
    reportId: next.id,
    snapshotId: next.snapshotId,
    decision: "rejected",
    confirmedCriteria: [],
  });
  assert.match((await api(path + "export")).markdown, /未验证 · 检查新版/);
});
