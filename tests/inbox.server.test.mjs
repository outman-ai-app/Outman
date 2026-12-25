import test from "node:test";
import assert from "node:assert/strict";
import { inbox } from "../packages/core/src/inbox.ts";
import { period, empty } from "../packages/core/src/cost.ts";
import { start, temp } from "./fixtures/service.mjs";
import { draft, register } from "./fixtures/projects.mjs";

test("inbox: scopes, partial prices, calendar rollover and expired requests", () => {
  const at = new Date(2026, 11, 31, 15).toISOString(),
    next = new Date(2027, 0, 1, 0, 1).toISOString();
  const date = period(at);
  const ledger = empty();
  ledger.entries.push(
    { at, projectId: "p", taskId: "a", estimate: 80 },
    { at, projectId: "q", taskId: "b", estimate: null },
    {
      at: new Date(2026, 10, 30, 15).toISOString(),
      projectId: "p",
      taskId: "a",
      paid: 20,
      estimate: 10,
    },
  );
  const costs = { ledger, days: { p: 100 }, month: 100 };
  const base = {
    id: "a",
    status: "running",
    projectId: "p",
    version: 1,
    reports: [],
    runs: [{ id: "r" }],
    notices: ["day:p" + date.day + ":80", "month:" + date.month + ":80"],
  };
  const request = {
    id: "correct",
    runId: "r",
    summary: "test token=secret",
    expires: Date.parse(at) + 60000,
  };
  const pending = {
    ...base,
    id: "b",
    status: "waiting_approval",
    notices: [],
    approvals: [
      { ...request, id: "bad", runId: "old" },
      { ...request, id: "late", expires: Date.parse(at) },
      { ...request, id: "used", decision: "deny" },
      request,
    ],
  };
  const failed = {
    ...base,
    id: "c",
    status: "check_failed",
    notices: [],
    runs: [{ repair: true }],
    limits: { retries: 1 },
    autoRepair: 1,
    reports: [
      {
        checks: [
          {
            spec: { program: "node", args: ["--test"] },
            status: "failed",
            output: "preamble\nError: token=private\nexpected 16\nactual 6",
          },
        ],
      },
    ],
  };
  const list = [
    base,
    pending,
    failed,
    { ...failed, id: "d", archived: true },
    { ...failed, id: "e", cleanedAt: at },
    { ...base, id: "f", notices: [], status: "draft" },
  ];
  const summary = inbox(list, costs, at);
  assert.equal(summary.running, 1);
  assert.deepEqual(
    summary.cards.map((c) => c.id),
    ["b", "c", "a"],
  );
  assert.equal(summary.cards[0].approval.id, "correct");
  assert.equal(summary.cards[0].approval.count, 1);
  assert.equal(summary.cards[1].retryLimit, true);
  assert.equal(summary.cards[1].autoLimit, true);
  assert.match(summary.cards[1].failure.excerpt, /expected 16/);
  assert.doesNotMatch(JSON.stringify(summary), /private|secret/);
  assert.deepEqual(
    summary.cards[2].budgets.map((b) => b.scope),
    ["day", "month"],
  );
  assert.deepEqual(summary.today, {
    day: date.day,
    micros: 80,
    missing: 1,
    estimated: true,
  });
  assert.deepEqual(
    inbox(list, costs, next).cards.map((c) => c.id),
    ["c"],
  );
  assert.equal(inbox(list, costs, next).today.micros, null);
  assert.equal(
    inbox(list, { ...costs, days: { p: 200 }, month: 200 }, at).counts.budget,
    0,
  );
  assert.deepEqual(ledger.alerts, []);
});
test("inbox: drafts excluded across projects, review, return, archive, restore and accept", async (t) => {
  const dir = temp(t),
    { api, until } = await start(t, dir, false);
  const p = await register(api, dir, "甲"),
    q = await register(api, dir, "乙");
  const a = (await draft(api, p, "甲任务")).task,
    b = (await draft(api, q, "乙任务")).task;
  const path = (x) => "tasks/" + x.id + "/";
  assert.deepEqual((await api("inbox")).items, []);
  for (const x of [a, b]) await api(path(x) + "checks", { version: x.version });
  const first = await until(a.id, "needs_review"),
    second = await until(b.id, "needs_review");
  const feed = await api("inbox");
  assert.equal(feed.counts.review, 2);
  assert.deepEqual(feed.cards, (await api("tasks")).inbox.cards);
  assert.deepEqual(
    feed.items.map((i) => i.projectId),
    [p.id, q.id],
  );
  const review = (x, decision) =>
    api(path(x) + "review", {
      decision,
      version: x.version,
      reason: "请处理长标题",
      reportId: x.reports.at(-1).id,
      snapshotId: x.reports.at(-1).snapshotId,
    });
  await review(first, "accepted");
  const rejected = (await review(second, "rejected")).task;
  const remaining = (await api("inbox")).cards;
  assert.deepEqual(
    remaining.map((c) => c.id),
    [b.id],
  );
  assert.deepEqual(remaining[0].reasons, ["checks"]);
  assert.equal(remaining[0].feedback, "请处理长标题");
  const archived = (
    await api(path(b) + "settings", {
      version: rejected.version,
      archived: true,
    })
  ).task;
  assert.deepEqual((await api("inbox")).cards, []);
  await api(path(b) + "settings", {
    version: archived.version,
    archived: false,
  });
  assert.equal((await api("inbox")).counts.checks, 1);
});
test("inbox: live approval, failure and budget share one card per task, actions stay scoped", async (t) => {
  const { api, until } = await start(t, temp(t));
  const { project } = await api("projects", { version: 0, trusted: true });
  async function run(mode) {
    const { task } = await api("projects/" + project.id + "/tasks", {
      version: project.version,
      mode,
      goal: mode,
    });
    await api("tasks/" + task.id + "/runs", { version: task.version });
    return task.id;
  }
  const a = await run("billing"),
    b = await run("copy");
  const waiting = await until(b, "waiting_approval"),
    failed = await until(a, "check_failed");
  const feed = await api("inbox");
  assert.equal(feed.items.length, 2);
  assert.equal(feed.cards[0].approval.id, waiting.approvals[0].id);
  assert.deepEqual(feed.cards[1].reasons, ["checks", "budget"]);
  assert.equal(feed.cards[1].failure.exitCode, 1);
  assert.match(feed.cards[1].failure.excerpt, /6 !== 16/);
  assert.equal(feed.cards[1].budgets[0].pct, 80);
  assert.equal(feed.today.micros, 800000);
  const req = waiting.approvals[0];
  await api("approvals/" + req.id + "/decision", {
    taskId: b,
    runId: req.runId,
    native: req.native,
    version: waiting.version,
    decision: "deny",
  });
  await until(b, "needs_review");
  assert.equal((await api("inbox")).counts.approval, 0);
  const timed = await api(
    "tasks/" + a + "/budget",
    { version: failed.version, seconds: 60 },
    200,
    "PUT",
  );
  assert.equal((await api("inbox")).counts.budget, 1);
  const raised = await api(
    "tasks/" + a + "/budget",
    { version: timed.task.version, task: 2000000 },
    200,
    "PUT",
  );
  const checks = await api("inbox");
  assert.equal(checks.counts.budget, 0);
  assert.equal(checks.counts.checks, 1);
  assert.equal(checks.counts.review, 1);
  await api("tasks/" + a + "/runs", {
    version: raised.task.version,
    repair: true,
  });
  const fixed = await until(a, "needs_review");
  assert.equal((await api("inbox")).counts.review, 2);
  const lowered = await api(
    "tasks/" + a + "/budget",
    { version: fixed.version, task: 1000000 },
    200,
    "PUT",
  );
  const report = fixed.reports.at(-1);
  await api("tasks/" + a + "/review", {
    version: lowered.task.version,
    decision: "rejected",
    reason: "边界情况",
    snapshotId: report.snapshotId,
    reportId: report.id,
  });
  const again = (await api("inbox")).cards.find((item) => item.id === a);
  assert.deepEqual(again.reasons, ["checks", "budget"]);
  assert.equal(again.feedback, "边界情况");
});
