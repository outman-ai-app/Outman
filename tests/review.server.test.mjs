import test from "node:test";
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { once } from "node:events";
import { join } from "node:path";
import { existsSync, readFileSync, writeFileSync } from "node:fs";
import { setTimeout as wait } from "node:timers/promises";
import { start, temp } from "./fixtures/service.mjs";
import { reviewDraft } from "./fixtures/review.mjs";
import { repairBlock } from "../packages/core/src/review.ts";
test("T13 T14 failed checks require explicit scoped waivers, real evidence survives restart and recheck", async (t) => {
  const dir = temp(t),
    s = await start(t, dir, false);
  const draft = await reviewDraft(s.api, dir);
  const path = "tasks/" + draft.id + "/";
  const enabled = (
    await s.api(path + "settings", { version: draft.version, autoRepair: 2 })
  ).task;
  await s.api(path + "checks", { version: enabled.version });
  const failed = await s.until(draft.id, "check_failed"),
    r = failed.reports.at(-1);
  assert.equal(r.repairStop, "no-run");
  assert.equal(failed.runs.length, 0);
  assert.deepEqual(
    r.checks.map((c) => c.exitCode),
    [0, 7],
  );
  assert.ok(r.checks.every((c) => c.end >= c.at));
  const body = {
    version: failed.version,
    reportId: r.id,
    snapshotId: r.snapshotId,
    decision: "accepted",
    confirmedCriteria: [0],
    reason: "已核对日期",
  };
  const waiver = {
    criteria: [1],
    checks: [r.checks[1].spec.id],
    reason: "海外时区待实测 token=placeholder",
  };
  await s.api(path + "review", body, 409);
  for (const invalid of [
    { reason: "  " },
    { criteria: [0] },
    { criteria: [1, 1] },
    { criteria: [2] },
    { checks: [] },
    { checks: ["node-version"] },
    { checks: [...waiver.checks, ...waiver.checks] },
    { criteria: [] },
  ]) {
    await s.api(
      path + "review",
      { ...body, waiver: { ...waiver, ...invalid } },
      400,
    );
  }
  const accepted = (await s.api(path + "review", { ...body, waiver })).task;
  assert.equal(accepted.status, "accepted");
  assert.equal(accepted.reports[0].result, "failed");
  assert.deepEqual(accepted.reports[0].checks, r.checks);
  await s.stop();
  const { api, until } = await start(t, dir, false);
  const old = await api(path + "export");
  assert.match(old.markdown, /人工豁免 · 海外时区待实测/);
  assert.match(old.markdown, /人工豁免（未验证） · 海外时区核验/);
  assert.match(old.markdown, /failed · exit 7 .*人工豁免/);
  assert.doesNotMatch(old.markdown, /placeholder|console.error|process.exit/);
  assert.equal((await api("inbox")).cards.length, 0);
  await api(
    path + "review",
    { ...body, waiver, version: accepted.version },
    409,
  );
  await api(path + "checks", { version: accepted.version });
  const next = await until(draft.id, "check_failed");
  assert.equal(next.reports.length, 2);
  assert.equal(next.reports[1].waiver, undefined);
  writeFileSync(join(draft.worktree, "later.txt"), "changed");
  await api(
    path + "review",
    { ...body, waiver, version: next.version, reportId: next.reports[1].id },
    409,
  );
  assert.ok((await api(path + "report")).reports[1].stale);
});
for (const crash of [false, true])
  test(
    "T13 T16 standalone checks retain completed evidence and omit the tail on " +
      (crash ? "service loss" : "stop"),
    async (t) => {
      const dir = temp(t),
        s = await start(t, dir, false),
        draft = await reviewDraft(s.api, dir, true);
      const path = "tasks/" + draft.id + "/",
        marker = join(draft.worktree, "node_modules/check-start");
      const ack = await s.api(path + "checks", { version: draft.version });
      for (let i = 0; i < 200 && !existsSync(marker); i++) await wait(50);
      assert.ok(existsSync(marker));
      if (crash) {
        const stopped = once(s.child, "exit");
        execFileSync(
          join(process.env.SystemRoot, "System32", "taskkill.exe"),
          ["/PID", String(s.child.pid), "/T", "/F"],
          { windowsHide: true },
        );
        await stopped;
      } else {
        await s.api(path + "cancel-checks", { version: draft.version }, 409);
        await s.api(path + "cancel-checks", { version: ack.version });
        await s.until(draft.id, "cancelled");
        await s.stop();
      }
      const { api } = await start(t, dir, false);
      const { task, markdown } = await api(path + "export");
      const r = task.reports[0];
      assert.equal(task.status, crash ? "interrupted" : "cancelled");
      assert.equal(r.result, task.status);
      assert.equal(r.checks[0].status, "passed");
      assert.ok(existsSync(join(dir, r.checks[0].evidence)));
      assert.equal(r.omitted.length, crash ? 2 : 1);
      assert.equal(r.omitted.at(-1).spec.id, task.specs.at(-1).id);
      assert.equal(r.omitted.at(-1).reason, task.status);
      if (!crash) assert.equal(r.checks[1].status, "cancelled");
      assert.match(markdown, crash ? /未确认 · 服务中断/ : /未执行 · 已取消/);
      assert.equal(task.pendingReport, undefined);
      assert.equal(readFileSync(marker, "utf8"), "1");
      assert.equal(existsSync(join(task.worktree, "not-run.txt")), false);
      await api(
        path + "review",
        {
          version: task.version,
          reportId: r.id,
          snapshotId: r.snapshotId,
          decision: "accepted",
          reason: "invalid",
          waiver: {
            criteria: [0, 1],
            checks: task.specs.slice(1).map((s) => s.id),
            reason: "invalid",
          },
        },
        409,
      );
    },
  );
test("T15 blocked permissions and unchanged failed snapshots stop automatic repair", () => {
  const report = {
    result: "failed",
    snapshotId: "v1",
    checks: [{ status: "failed" }],
  };
  const task = { runs: [{ id: "r" }], autoRepair: 2, reports: [report] };
  assert.equal(
    repairBlock(
      { ...task, approvals: [{ runId: "r", decision: "deny" }] },
      false,
    ),
    "permission",
  );
  assert.equal(
    repairBlock(
      { ...task, approvals: [{ runId: "old", decision: "deny" }] },
      false,
    ),
    undefined,
  );
  assert.equal(
    repairBlock({ ...task, reports: [report, report] }, false),
    "unchanged",
  );
  assert.equal(
    repairBlock(
      { ...task, reports: [{ ...report, checks: [{ status: "timeout" }] }] },
      false,
    ),
    "execution",
  );
});
