import test from "node:test";
import assert from "node:assert/strict";
import { appendFileSync } from "node:fs";
import { setTimeout as wait } from "node:timers/promises";
import { usageSummary, usageRecords } from "../packages/core/src/usage-view.ts";
import { logs, seedLogs } from "./fixtures/usage.mjs";
import { temp, start } from "./fixtures/service.mjs";

test("Usage buckets preserve partial prices, unknown units and same-minute comparisons without individual records", () => {
  const sample = {
    taskId: "t",
    projectId: "p",
    agent: "codex",
    model: "test",
    provider: "default",
    repair: true,
    runId: "private-run",
    id: "private-entry",
    at: new Date(2026, 9, 1, 10, 23).toISOString(),
    units: { input: 2, read: 3, write: 4, output: 5 },
    estimate: null,
  };
  const rows = [
    { ...sample, paid: 10 },
    { ...sample, estimate: 20 },
    sample,
    { ...sample, units: null },
    { ...sample, at: new Date(2026, 9, 1, 10, 24).toISOString() },
  ];
  const result = usageSummary(rows, new Date(2026, 9, 2, 10, 23));
  assert.equal(result.buckets.length, 3);
  const [a, b, c] = result.buckets;
  assert.deepEqual([a.count, a.cost, a.priced, a.estimated], [3, 30, 2, true]);
  assert.deepEqual(a.units, { input: 6, read: 9, write: 12, output: 15 });
  assert.equal(b.units, null);
  assert.equal(c.minute, 24);
  assert.doesNotMatch(
    JSON.stringify(result),
    /private-|"(at|runId|id|paid|price|estimate)":/,
  );
  assert.equal(
    usageRecords(rows, {
      view: "records",
      repair: "1",
      firstDay: a.day,
      lastDay: a.day,
    }).rows.length,
    5,
  );
  assert.equal(
    usageRecords(rows, { view: "export", firstDay: a.day + 1 }).rows.length,
    0,
  );
});

test("Usage summary has no details, explicit requests page 40 records, export includes every match", async (t) => {
  const dir = temp(t),
    { file, count } = seedLogs(dir);
  for (let n = 300; n <= 8500; n += 100)
    appendFileSync(file, JSON.stringify(count(n)) + "\n");
  const { api } = await start(t, dir, false, 0, {
    ...process.env,
    ...logs(dir),
  });
  const path = "usage?logs=1&view=";
  let summary = await api(path + "summary");
  while (summary.logs.scanning) {
    await wait(100);
    summary = await api(path + "summary");
  }
  assert.ok(!("rows" in summary));
  assert.equal(summary.buckets.length, 3);
  assert.equal(
    summary.buckets.reduce((n, b) => n + b.count, 0),
    87,
  );
  const { day } = summary.buckets[0];
  const filter =
    "&model=Codex&agent=codex&provider=external&repair=external&firstDay=" +
    day +
    "&lastDay=" +
    day;
  const pages = [];
  for (const offset of [0, 40, 80]) {
    const data = await api(path + "records" + filter + "&offset=" + offset);
    assert.equal(data.rows.length, offset === 80 ? 5 : 40);
    assert.equal(data.more, offset !== 80);
    pages.push(...data.rows);
  }
  assert.equal(new Set(pages.map((r) => r.id)).size, 85);
  assert.deepEqual((await api(path + "export" + filter)).rows, pages);
  assert.deepEqual((await api(path + "records&repair=0")).rows, []);
  assert.deepEqual((await api(path + "records&lastDay=" + (day - 1))).rows, []);
  assert.deepEqual((await api("usage?view=summary")).buckets, []);
  assert.equal((await api("usage?logs=1")).rows.length, 87);
});
