import { test } from "node:test";
import assert from "node:assert/strict";
import {
  normalize,
  estimate,
  delta,
  empty,
  record,
  reconcile,
  totals,
  summarizeRuns,
  budget,
} from "../packages/core/src/cost.ts";
const price = {
    id: "1",
    rates: { input: 2000000, read: 500000, output: 8000000 },
  },
  at = new Date(2026, 0, 31, 20).toISOString(),
  entry = { taskId: "t", projectId: "p", runId: "r", id: "x", price, at };
test("T09 per-turn totals keep mixed estimates and missing usage separate", () => {
  const l = empty(),
    units = { input: 10, read: 2, write: 0, output: 1 };
  record(l, { ...entry, units, paid: 14 });
  record(l, { ...entry, id: "y", units });
  record(l, { ...entry, id: "z", runId: "missing", units: null });
  record(l, { ...entry, id: "zero", runId: "free", units: null, paid: 0 });
  assert.deepEqual(summarizeRuns(l.entries), {
    r: {
      units: { input: 20, read: 4, write: 0, output: 2 },
      micros: 43,
      estimated: true,
    },
    missing: { units: null, micros: null, estimated: true },
    free: { units: null, micros: 0, estimated: false },
  });
});
test("T09 30000 → 27000, missing, cache, retry and version", () => {
  const l = empty(),
    units = normalize(
      {
        inputTokens: 10000,
        cachedInputTokens: 4000,
        cacheWriteInputTokens: 0,
        outputTokens: 2000,
        reasoningOutputTokens: 500,
      },
      true,
    );
  assert.deepEqual(
    units,
    normalize(
      {
        input_tokens: 6000,
        cache_read_input_tokens: 4000,
        cache_creation_input_tokens: 0,
        output_tokens: 2000,
      },
      false,
    ),
  );
  assert.equal(estimate(units, price), 30000);
  record(l, { ...entry, units });
  record(l, { ...entry, units });
  assert.equal(totals(l.entries).micros, 30000);
  reconcile(l, "x", 27000);
  assert.equal(totals(l.entries).micros, 27000);
  assert.equal(l.entries[0].estimate, 30000);
  assert.equal(estimate(units), null);
  assert.equal(normalize({ inputTokens: 1 }, true), null);
  record(l, {
    ...entry,
    units,
    id: "retry",
    runId: "r2",
    price: { id: "2", rates: { ...price.rates, input: 3000000 } },
  });
  assert.equal(totals(l.entries).micros, 63000);
  assert.equal(estimate(units, { id: "3", rates: {} }), null);
});
test("T10 cumulative replay late restart baseline reset", () => {
  let l = empty(),
    sum = 0;
  for (const input of [100, 150, 150, 120, 180]) {
    sum += delta(l, "a/0", { input, output: 0, read: 0, write: 0 }).input;
    l = JSON.parse(JSON.stringify(l));
  }
  assert.equal(sum, 180);
  sum += delta(l, "a/1", { input: 20, output: 0, read: 0, write: 0 }).input;
  assert.equal(sum, 200);
  assert.equal(
    delta(l, "other/thread", { input: 20, output: 0, read: 0, write: 0 }, true),
    null,
  );
});
test("T11 and T12 soft limits, budget change, month boundary, late bill", () => {
  const l = empty(),
    alerts = [];
  let prev = 0;
  for (const n of [790000, 800000, 850000, 1020000]) {
    record(l, { ...entry, units: null, id: String(n), cli: n - prev });
    prev = n;
    const r = budget(l, "t", "p", { task: 1000000 }, at);
    alerts.push(...r.alerts);
    assert.equal(r.blocked, n >= 1000000);
  }
  assert.equal(alerts.filter((a) => a.endsWith(":80")).length, 1);
  assert.equal(totals(l.entries).micros, 1020000);
  assert.equal(budget(l, "t", "p", { task: 1100000 }, at).blocked, false);
  const cap = { day: 1000000, month: 1000000 };
  assert.ok(budget(l, "other", "p", cap, at).blocked);
  assert.ok(
    !budget(l, "other", "p", cap, new Date(2026, 1, 1).toISOString()).blocked,
  );
  reconcile(l, "790000", 500000);
  assert.equal(totals(l.entries).micros, 730000);
});

test("T12 task, project-day and global-month scopes stay separate", () => {
  const l = empty();
  const usd = (id, taskId, projectId, at, amount) =>
    record(l, {
      taskId,
      projectId,
      runId: id,
      id,
      at,
      agent: "fixture",
      provider: "default",
      model: "default",
      repair: false,
      units: null,
      cli: amount,
    });
  const jan = new Date(2026, 0, 30, 12).toISOString();
  const nextDay = new Date(2026, 0, 31, 12).toISOString();
  const feb = new Date(2026, 1, 1, 12).toISOString();
  usd("a", "task-a", "project-a", jan, 600000);
  usd("b", "task-b", "project-a", jan, 400000);
  usd("c", "task-c", "project-b", jan, 400000);
  const cap = { task: 700000, day: 1000000, month: 1200000 };
  const first = budget(l, "task-a", "project-a", cap, jan);
  assert.equal(first.blocked, true);
  assert.ok(first.alerts.includes("task:task-a:80"));
  assert.ok(first.alerts.includes("day:project-a2026-1-30:100"));
  assert.ok(first.alerts.includes("month:2026-1:100"));
  assert.equal(
    budget(l, "task-a", "project-a", { day: 1000000 }, nextDay).blocked,
    false,
  );
  assert.equal(
    budget(l, "task-a", "project-a", { month: 1200000 }, nextDay).blocked,
    true,
  );
  assert.equal(
    budget(
      l,
      "task-b",
      "project-a",
      { task: 700000, day: 1100000, month: 1500000 },
      jan,
    ).blocked,
    false,
  );
  assert.equal(
    budget(l, "task-c", "project-b", { day: 1000000, month: 1200000 }, jan)
      .blocked,
    true,
  );
  assert.equal(
    budget(l, "task-a", "project-a", { day: 1000000, month: 1200000 }, feb)
      .blocked,
    false,
  );
  usd("d", "task-d", "project-a", feb, 300000);
  assert.equal(
    budget(l, "task-d", "project-a", { day: 1000000, month: 1500000 }, feb)
      .blocked,
    false,
  );
  assert.equal(
    budget(l, "task-d", "project-a", { day: 1000000, month: 200000 }, feb)
      .blocked,
    true,
  );
});
