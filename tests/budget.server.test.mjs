import { test } from "node:test";
import assert from "node:assert/strict";
import { existsSync, writeFileSync, readFileSync } from "node:fs";
import { setTimeout as wait } from "node:timers/promises";
import { dirname, join } from "node:path";
import { execFileSync } from "node:child_process";
import { start, temp } from "./fixtures/service.mjs";
import { draft, register } from "./fixtures/projects.mjs";

async function demo(t) {
  const app = await start(t, temp(t));
  const { api } = app;
  const { project } = await api("projects", { version: 0, trusted: true });
  return {
    ...app,
    create: async (mode) =>
      (
        await api("projects/" + project.id + "/tasks", {
          version: project.version,
          goal: mode,
          mode,
        })
      ).task,
    run: (a, status = 200) =>
      api("tasks/" + a.id + "/runs", { version: a.version }, status),
    limit: async (a, fields) =>
      (
        await api(
          "tasks/" + a.id + "/budget",
          { version: a.version, ...fields },
          200,
          "PUT",
        )
      ).task,
  };
}

test("T12 T15 late accounting after cancel and after accepted repair cannot replace evidence", async (t) => {
  const dir = temp(t);
  const preload = new URL("./fixtures/late-events.mjs", import.meta.url);
  const { api, until } = await start(t, dir, false, 0, {
    SystemRoot: process.env.SystemRoot,
    TEMP: dir,
    TMP: dir,
    USERPROFILE: dir,
    HOME: dir,
    APPDATA: dir,
    LOCALAPPDATA: dir,
    NODE_OPTIONS: "--import=" + preload.href,
    Path: [
      process.env.SystemRoot + "\\System32",
      dirname(
        execFileSync("where.exe", ["git.exe"], { encoding: "utf8" }).split(
          /\r?\n/,
        )[0],
      ),
    ].join(";"),
  });
  const p = await register(api, dir, "返工");
  let { task } = await api("projects/" + p.id + "/tasks", {
    version: p.version,
    goal: "only three",
    agent: "codex",
    checkIds: ["node-test"],
    confirmed: true,
  });
  const path = "tasks/" + task.id + "/";
  writeFileSync(
    join(task.worktree, "value.test.mjs"),
    "import value from './value.mjs'; if(value!==3) throw Error('expected three')",
  );
  task = (
    await api(path + "settings", { version: task.version, autoRepair: 2 })
  ).task;
  await api(path + "runs", { version: task.version });
  const pending = await until(task.id, "waiting_approval", "failed");
  assert.equal(pending.status, "waiting_approval");
  await api("runs/" + pending.runs[0].id + "/interrupt", {
    taskId: task.id,
    version: pending.version,
  });
  const stopped = await until(task.id, "cancelled");
  const usage = async () => (await api("usage?taskId=" + task.id)).rows;
  assert.deepEqual(
    (await usage()).map((x) => x.units.input),
    [100, 50],
  );
  await api(path + "runs", { version: stopped.version });
  const done = await until(task.id, "needs_review", "check_failed", "failed");
  assert.equal(done.status, "needs_review");
  assert.equal(done.runs.length, 3);
  assert.ok(done.runs[2].repair);
  assert.deepEqual(
    done.reports.map((x) => x.result),
    ["failed", "passed"],
  );
  const report = done.reports.at(-1);
  const accepted = (
    await api(path + "review", {
      version: done.version,
      reportId: report.id,
      snapshotId: report.snapshotId,
      decision: "accepted",
      reason: "verified",
    })
  ).task;
  writeFileSync(join(dir, "accepted.flag"), "ok");
  const flag = join(dir, "delivered.flag");
  for (let i = 0; i < 100 && !existsSync(flag); i++) await wait(50);
  assert.equal(readFileSync(flag, "utf8"), "true");
  const after = (await api("tasks/" + task.id)).task;
  assert.equal(after.status, "accepted");
  assert.equal(after.version, accepted.version);
  assert.deepEqual(after.reports, accepted.reports);
  assert.deepEqual(after.approvals, accepted.approvals);
  assert.deepEqual(after.runs.at(-1), accepted.runs.at(-1));
  assert.doesNotMatch(
    JSON.stringify(await api(path + "conversation")),
    /stale-body|stale-tool|stale-output|old-approval/,
  );
  const rows = await usage();
  assert.deepEqual(
    rows.map((x) => x.units.input),
    [100, 50, 50, 100, 50],
  );
  assert.equal(rows.at(-1).runId, done.runs[1].id);
});

for (const scope of ["day", "month"]) {
  test(
    "T12 lowering a shared " +
      scope +
      " budget closes already pending and queued runs",
    async (t) => {
      const { api, create, limit, until, run } = await demo(t);
      const first = await create("billing");
      await run(first);
      const charged = await until(first.id, "check_failed");
      const waiting = [];
      for (let i = 0; i < 3; i++) {
        const task = await create("copy");
        await run(task);
        waiting.push(
          await until(task.id, i === 2 ? "queued" : "waiting_approval"),
        );
      }
      await limit(charged, { [scope]: 800000 });
      for (const item of waiting) {
        const ended = await until(item.id, "budget_blocked");
        assert.equal(ended.runs.length, 1);
        assert.ok(ended.runs[0].end);
        if (item.status === "queued") assert.equal(ended.approvals, undefined);
        else assert.equal(ended.approvals[0].decision, "expired");
        assert.ok(!existsSync(join(item.worktree, "messages.md")));
      }
      assert.equal((await api("usage")).micros, 800000);
    },
  );
  test(
    "T12 shared " +
      scope +
      " cap stops approval, closes queued run, preserves actual cost",
    async (t) => {
      const { api, until, create, run, limit } = await demo(t);
      const waiting = await create("copy");
      const billing = await limit(await create("billing"), { [scope]: 790000 });
      const third = await create("copy");
      await run(waiting);
      const pending = await until(waiting.id, "waiting_approval");
      await run(billing);
      await run(third);
      await until(third.id, "queued");
      for (const a of [waiting, billing, third]) {
        const stopped = await until(
          a.id,
          "budget_blocked",
          "check_failed",
          "cancelled",
        );
        assert.equal(stopped.status, "budget_blocked");
        assert.equal(stopped.runs[0].status, "budget_blocked");
        assert.ok(stopped.runs[0].end);
        assert.ok(!existsSync(join(a.worktree, "messages.md")));
        if (a === third) assert.equal(stopped.approvals, undefined);
        if (a === waiting) {
          assert.equal(stopped.approvals[0].decision, "expired");
          const req = pending.approvals[0];
          assert.equal(
            (
              await api(
                "approvals/" + req.id + "/decision",
                {
                  taskId: a.id,
                  runId: req.runId,
                  native: req.native,
                  decision: "allow",
                  version: stopped.version,
                },
                400,
              )
            ).code,
            "STALE_APPROVAL",
          );
        }
        assert.equal((await run(stopped, 409)).code, "BUDGET_BLOCKED");
      }
      assert.equal((await api("usage")).micros, 800000);
      const updated = await limit((await api("tasks/" + billing.id)).task, {
        [scope]: 2000000,
        task: 2000000,
      });
      await run(updated);
      const retried = await until(billing.id, "check_failed");
      assert.equal(retried.runs.length, 2);
      assert.equal((await api("usage")).micros, 1600000);
      assert.equal((await api("tasks/" + third.id)).task.runs.length, 1);
    },
  );
}

test("T12 timeout expires pending approval and retains inbox notice", async (t) => {
  const { create, limit, run, until, api } = await demo(t);
  const task = await limit(await create("copy"), { seconds: 2 });
  await run(task);
  await until(task.id, "waiting_approval");
  const ended = await until(task.id, "cancelled");
  assert.equal(ended.approvals[0].decision, "expired");
  assert.deepEqual(ended.notices, ["TIMEOUT"]);
  assert.equal(ended.runs[0].error, "TIMEOUT");
  assert.equal((await api("inbox")).items[0].id, task.id);
  assert.ok(!existsSync(join(task.worktree, "messages.md")));
});

test("T12 unpriced tasks can set time only, a partial price cannot enable a cap", async (t) => {
  const dir = temp(t);
  const { api } = await start(t, dir, false);
  const p = await register(api, dir, "无价格");
  const { task } = await draft(api, p, "no model");
  const url = "tasks/" + task.id + "/budget";
  for (const price of [undefined, { rates: {} }, { rates: { input: 1 } }])
    assert.equal(
      (await api(url, { version: task.version, price, task: 10 }, 400, "PUT"))
        .code,
      "PRICE_REQUIRED",
    );
  const timed = (
    await api(url, { version: task.version, seconds: 30 }, 200, "PUT")
  ).task;
  assert.deepEqual(timed.limits, { seconds: 30 });
  assert.equal(timed.price, undefined);
});

test("T15 repeated failure respects stricter retry cap and keeps original evidence", async (t) => {
  const { create, limit, run, until, api } = await demo(t);
  const task = await limit(await create("billing"), { retries: 1 });
  const url = "tasks/" + task.id + "/";
  const enabled = (
    await api(url + "settings", { version: task.version, autoRepair: 2 })
  ).task;
  writeFileSync(
    join(task.worktree, "independent.test.mjs"),
    "throw Error('independent failure')",
  );
  await run(enabled);
  const ended = await until(task.id, "check_failed");
  assert.equal(ended.goal, task.goal);
  assert.equal(ended.runs.length, 2);
  assert.equal(ended.runs[1].parent, ended.runs[0].id);
  assert.equal(ended.reports.length, 2);
  assert.notEqual(ended.reports[0].snapshotId, ended.reports[1].snapshotId);
  for (const r of ended.reports)
    assert.match(r.checks[0].output, /independent failure/);
  assert.equal(
    (await api(url + "runs", { version: ended.version, repair: true }, 400))
      .code,
    "RETRY_LIMIT",
  );
  assert.equal((await api("usage")).micros, 850000);
});
