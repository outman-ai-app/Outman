import { test } from "node:test";
import assert from "node:assert/strict";
import { temp, start } from "./fixtures/service.mjs";
import { readFileSync, writeFileSync, existsSync } from "node:fs";
import { join } from "node:path";
import { randomUUID } from "node:crypto";
import { execFileSync } from "node:child_process";
test("T01 T02 T03 T21 production Nitro + two Git trees, failing process, repair, SSE and restart", async (t) => {
  const dir = temp(t),
    s = await start(t, dir),
    { api, until, url, headers } = s;
  assert.equal((await api("health")).ready, true);
  assert.equal((await fetch(url + "events")).status, 401);
  assert.equal(
    (await fetch(url + "health", { headers: { ...headers, Origin: "null" } }))
      .status,
    403,
  );
  const { project: p } = await api("projects", { version: 0, trusted: true });
  const file = join(p.root, "README.md");
  writeFileSync(file, "dirty 中文\n");
  const cmd = { version: p.version, goal: "计费功能", commandId: randomUUID() };
  const create = "projects/" + p.id + "/tasks";
  const { task: a } = await api(create, cmd);
  assert.deepEqual(await api(create, cmd), { task: a });
  const { task: b } = await api(create, {
    version: p.version,
    goal: "另一个任务",
  });
  assert.notEqual(a.branch, b.branch);
  assert.notEqual(a.worktree, b.worktree);
  assert.equal(a.base, b.base);
  assert.equal(
    execFileSync("git", ["rev-parse", "HEAD"], {
      cwd: a.worktree,
      encoding: "utf8",
    }).trim(),
    p.head,
  );
  const path = "tasks/" + a.id + "/";
  await api(path + "checks", { version: a.version, command: "bad" }, 400);
  await api(path + "runs", { version: a.version });
  const failed = await until(a.id, "check_failed", "failed");
  assert.equal(failed.status, "check_failed", JSON.stringify(failed.log));
  const first = failed.reports[0].checks[0];
  assert.equal(first.exitCode, 1);
  assert.match(first.output, /6 !== 16|expected: 16/);
  const diff = await api(path + "diff");
  assert.ok(diff.untracked.includes("billing.mjs"));
  assert.match(diff.diff, /input\*2/);
  assert.equal(existsSync(join(b.worktree, "billing.mjs")), false);
  const stream = await fetch(url + "events?after=2", {
    headers,
    signal: AbortSignal.timeout(5000),
  });
  const reader = stream.body.pipeThrough(new TextDecoderStream()).getReader();
  let text = "";
  while (!text.includes("check.finished")) text += (await reader.read()).value;
  await reader.cancel();
  assert.match(text, /run.output/);
  assert.match(text, /id: 3\n/);
  const testFile = join(a.worktree, "billing.test.mjs"),
    old = readFileSync(testFile);
  await api(path + "runs", { version: failed.version, repair: true });
  const fixed = await until(a.id, "needs_review", "failed", "check_failed");
  assert.equal(fixed.status, "needs_review");
  const { conversation } = await api("tasks?conversation=" + a.id);
  assert.equal(conversation.taskId, a.id);
  assert.deepEqual(conversation, await api(path + "conversation"));
  assert.deepEqual(
    (await api("tasks?conversation=" + a.id + "&conversationPageSize=64"))
      .conversation,
    conversation,
  );
  await api("tasks?conversation=" + a.id + "&conversationPageSize=257", undefined, 400);
  await api(path + "conversation?pageSize=257", undefined, 400);
  assert.deepEqual(
    [...new Set(conversation.items.map((x) => x.runId))],
    fixed.runs.map((r) => r.id),
  );
  const code = fixed.runs.map((run) =>
    conversation.items
      .filter((x) => x.runId === run.id)
      .map((x) => x.text)
      .join(""),
  );
  assert.match(code[0], /```js/);
  assert.doesNotMatch(code[0], /output\*5/);
  assert.match(code[1], /output\*5/);
  assert.deepEqual((await api("tasks/" + b.id + "/conversation")).items, []);
  const cursor = conversation.items.at(-1).seq;
  assert.deepEqual(
    (await api(path + "conversation?before=" + cursor)).items,
    conversation.items.slice(0, -1),
  );
  await api(path + "conversation?before=-1", undefined, 400);
  assert.deepEqual(readFileSync(testFile), old);
  assert.equal(readFileSync(file, "utf8"), "dirty 中文\n");
  await s.stop();
  const s2 = await start(t, dir);
  assert.equal((await fetch(s2.url + "health", { headers })).status, 401);
  const data = await s2.api("tasks/" + a.id);
  assert.deepEqual(await s2.api(path + "conversation"), conversation);
  await s2.api(path + "runs", {
    version: data.task.version,
    message: "继续检查",
  });
  const blocked = await s2.until(
    a.id,
    "budget_blocked",
    "cancelled",
    "check_failed",
  );
  assert.equal(blocked.status, "budget_blocked");
  assert.ok(blocked.notices.some((x) => x.endsWith(":100")));
  assert.deepEqual(
    data.task.reports.map((r) => r.checks[0].exitCode),
    [1, 0],
  );
  assert.equal(
    readFileSync(join(dir, "workspace.sqlite")).subarray(0, 15).toString(),
    "SQLite format 3",
  );
});
