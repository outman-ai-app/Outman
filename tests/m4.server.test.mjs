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
  budget,
} from "../packages/core/src/cost.ts";
const price = {
    id: "1",
    rates: { input: 2000000, read: 500000, output: 8000000 },
  },
  at = new Date(2026, 0, 31, 20).toISOString(),
  entry = { taskId: "t", projectId: "p", runId: "r", id: "x", price, at };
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
