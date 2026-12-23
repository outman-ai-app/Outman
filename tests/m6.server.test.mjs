import { test } from "node:test";
import assert from "node:assert/strict";
import { start, temp } from "./fixtures/service.mjs";
import { execFileSync } from "node:child_process";
import { join } from "node:path";
import { existsSync, writeFileSync } from "node:fs";
import { get, createServer } from "node:http";
import { once } from "node:events";
import { DatabaseSync } from "node:sqlite";
test("T01 empty repo, non-git, unavailable Git and CLI", async (t) => {
  const root = temp(t),
    s = await start(t, temp(t), false);
  const register = () =>
    s.api("projects", { root, version: 0, trusted: true }, 400);
  assert.equal((await register()).code, "NOT_GIT");
  execFileSync("git", ["init", "-b", "main"], { cwd: root });
  assert.equal((await register()).code, "EMPTY_REPO");
  await s.stop();
  const no = await start(t, temp(t), false, 0, {
    SystemRoot: process.env.SystemRoot,
    TEMP: process.env.TEMP,
    Path: process.env.SystemRoot + "\\System32",
  });
  assert.equal((await no.api("health")).git, false);
  assert.ok((await no.api("agents")).agents.every((x) => !x.available));
  assert.equal(
    (await no.api("projects", { root, version: 0, trusted: true }, 400)).code,
    "GIT_MISSING",
  );
});
test("T21 occupied port retry, forged Host, Origin, cursor reconnect and no duplicate usage", async (t) => {
  let traffic = 0;
  const occupied = createServer((req, res) => {
    traffic++;
    res.end();
  });
  occupied.listen(0, "127.0.0.1");
  await once(occupied, "listening");
  t.after(() => occupied.close());
  const port = occupied.address().port;
  const s = await start(t, temp(t), true, port);
  assert.notEqual(port, s.port);
  assert.equal(traffic, 0);
  const status = (headers) =>
    new Promise((ok, fail) =>
      get(
        s.url + "health",
        { headers: { ...s.headers, ...headers } },
        (res) => {
          res.resume();
          ok(res.statusCode);
        },
      ).on("error", fail),
    );
  assert.equal(await status({ Host: "example.invalid" }), 403);
  assert.equal(await status({ Origin: "https://example.invalid" }), 403);
  const { project } = await s.api("projects", { trusted: true, version: 0 });
  const { task } = await s.api("projects/" + project.id + "/tasks", {
    goal: "billing",
    version: project.version,
  });
  await s.api("tasks/" + task.id + "/runs", { version: task.version });
  await s.until(task.id, "check_failed");
  const { lastEventSeq } = await s.api("tasks");
  async function read(after, end) {
    const r = await fetch(s.url + "events?after=" + after, {
      headers: s.headers,
      signal: AbortSignal.timeout(5000),
    });
    const reader = r.body.pipeThrough(new TextDecoderStream()).getReader();
    let text = "";
    while (!text.includes("id: " + end + "\n"))
      text += (await reader.read()).value;
    await reader.cancel();
    return [...text.matchAll(/^id: (\d+)$/gm)]
      .map((x) => +x[1])
      .filter((n) => n <= end);
  }
  assert.deepEqual(
    [...(await read(0, 2)), ...(await read(2, lastEventSeq))],
    Array.from({ length: lastEventSeq }, (_, i) => i + 1),
  );
  assert.equal((await s.api("usage")).micros, 800000);
});
test("T16 T22 kill production service during approval, no automatic restart, archive retains files", async (t) => {
  const dir = temp(t),
    s = await start(t, dir);
  const { project: p } = await s.api("projects", { version: 0, trusted: true });
  const { task: a } = await s.api("projects/" + p.id + "/tasks", {
    version: p.version,
    goal: "copy",
    mode: "copy",
  });
  await s.api("tasks/" + a.id + "/runs", { version: a.version });
  const pending = await s.until(a.id, "waiting_approval");
  const exit = once(s.child, "exit");
  s.child.kill();
  await exit;
  const next = await start(t, dir);
  const current = await next.until(a.id, "interrupted");
  assert.equal(current.runs.length, 1);
  assert.equal(current.approvals[0].decision, "expired");
  await next.api(
    "approvals/" + pending.approvals[0].id + "/decision",
    {
      version: current.version,
      taskId: a.id,
      runId: current.runs[0].id,
      native: "copy",
      decision: "allow",
    },
    400,
  );
  await next.api("tasks/" + a.id + "/settings", {
    version: current.version,
    archived: true,
  });
  assert.ok(existsSync(join(a.worktree, "README.md")));
  assert.ok(!existsSync(join(a.worktree, "messages.md")));
});
test("T22 migrate v1 with backup, parallel projects and restricted check environment", async (t) => {
  const dir = temp(t),
    file = join(dir, "workspace.sqlite");
  const db = new DatabaseSync(file);
  db.exec(
    "CREATE TABLE projects(id TEXT PRIMARY KEY,doc TEXT); CREATE TABLE tasks(id TEXT PRIMARY KEY,project TEXT,doc TEXT);CREATE TABLE commands(id TEXT PRIMARY KEY,digest TEXT,result TEXT);CREATE TABLE events(seq INTEGER PRIMARY KEY,eventId TEXT UNIQUE,task TEXT,doc TEXT);PRAGMA user_version=1;",
  );
  db.prepare("INSERT INTO projects VALUES(?,?)").run(
    "original",
    '{"id":"original"}',
  );
  db.close();
  const s = await start(t, dir, false, 0, {
    ...process.env,
    AW_SENTINEL: "synthetic",
  });
  assert.ok(existsSync(file + ".v1.bak"));
  assert.equal((await s.api("projects")).projects[0].id, "original");
  const tasks = [];
  for (let i = 0; i < 2; i++) {
    const root = temp(t);
    const git = (...args) => execFileSync("git", args, { cwd: root });
    git("init", "-b", "main");
    writeFileSync(
      join(root, "env.test.mjs"),
      "import assert from 'node:assert/strict';assert.equal(process.env.AW_SENTINEL,undefined);assert.ok(!Object.values(process.env).some(v=>/^[a-f0-9]{64}$/.test(v)))",
    );
    git("add", "env.test.mjs");
    git(
      "-c",
      "user.name=Test",
      "-c",
      "user.email=test@example.invalid",
      "-c",
      "commit.gpgsign=false",
      "commit",
      "-m",
      "init",
    );
    const { project: p } = await s.api("projects", {
      root,
      version: 0,
      trusted: true,
    });
    tasks.push(
      (
        await s.api("projects/" + p.id + "/tasks", {
          version: p.version,
          goal: "env",
          agent: "codex",
          confirmed: true,
          checkIds: ["node-test"],
        })
      ).task,
    );
  }
  await Promise.all(
    tasks.map((a) =>
      s.api("tasks/" + a.id + "/checks", { version: a.version }),
    ),
  );
  for (const a of tasks) {
    const item = await s.until(a.id, "needs_review", "check_failed", "failed");
    assert.equal(item.reports[0].checks[0].exitCode, 0);
  }
});
