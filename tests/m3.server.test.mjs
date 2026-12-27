import { test } from "node:test";
import assert from "node:assert/strict";
import { resolve } from "node:path";
import { execFileSync } from "node:child_process";
import { createServer } from "node:http";
import { once } from "node:events";
import { randomUUID } from "node:crypto";
import { start, temp } from "./fixtures/service.mjs";
import { claude, endpoint } from "../packages/adapters/src/claude.ts";
import { codex } from "../packages/adapters/src/codex.ts";
import { existsSync } from "node:fs";
import { join } from "node:path";
test("T07 T08 concurrent protocol replay + two independent custom endpoint environments", async (t) => {
  const calls = [];
  const server = createServer(async (req, res) => {
    let s = "";
    for await (const c of req) s += c;
    calls.push([req.headers["x-api-key"], JSON.parse(s).model]);
    res.end("{}");
  });
  server.listen(0, "127.0.0.1");
  await once(server, "listening");
  t.after(() => server.close());
  const base = "http://127.0.0.1:" + server.address().port;
  const input = {
      cwd: temp(t),
      message: "sample",
      signal: new AbortController().signal,
    },
    c = [],
    d = [],
    hooks = {
      session: () => {},
      approve: async () => false,
      text: (s) => c.push(s),
      usage: (id) => c.push(id),
    };
  const keys = [randomUUID(), randomUUID()];
  const run = (i) =>
    claude(
      input,
      hooks,
      { base, key: keys[i], model: "example" + i },
      process.execPath,
      [resolve("tests/fixtures/claude.mjs")],
    );
  await Promise.all([
    run(0),
    codex(
      input,
      { ...hooks, text: (s) => d.push(s), usage: () => {} },
      process.execPath,
      [resolve("tests/fixtures/codex.mjs")],
    ),
  ]);
  await run(1);
  assert.deepEqual(c, ["Claude answer", "msg1", "Claude answer", "msg1"]);
  assert.deepEqual(d, ["你好", "decline"]);
  assert.deepEqual(
    calls,
    keys.map((k, i) => [k, "example" + i]),
  );
  for (const invalid of [
    "https://",
    "https:example.com",
    "https://example.com#",
    "https://example.com?test",
    "https://example.com/a b",
    "http://example.com",
  ])
    assert.throws(() => endpoint(invalid), /INVALID_ENDPOINT/);
  assert.throws(() => endpoint("https://user@example.com"));
});

test("T07 two server tasks stream independently and write only to their own worktrees", async (t) => {
  const { api, until } = await start(t, temp(t));
  const { project } = await api("projects", { version: 0, trusted: true });
  const create = async (goal, mode) => {
    const { task } = await api("projects/" + project.id + "/tasks", {
      version: project.version,
      goal,
      mode,
    });
    await api("tasks/" + task.id + "/runs", { version: task.version });
    return task;
  };
  const [billing, copy] = await Promise.all([
    create("billing", "billing"),
    create("copy", "copy"),
  ]);
  const [b, c] = await Promise.all([
    until(billing.id, "needs_review", "failed", "check_failed"),
    until(copy.id, "waiting_approval"),
  ]);
  assert.ok(b.runs[0].id !== c.runs[0].id);
  assert.ok(existsSync(join(b.worktree, "billing.mjs")));
  assert.equal(existsSync(join(c.worktree, "billing.mjs")), false);
  const approval = c.approvals.find((x) => !x.decision);
  assert.ok(approval);
  await api("approvals/" + approval.id + "/decision", {
    taskId: c.id,
    runId: approval.runId,
    native: approval.native,
    decision: "allow",
    version: c.version,
  });
  const done = await until(c.id, "needs_review", "failed", "check_failed");
  assert.ok(existsSync(join(done.worktree, "messages.md")));
  assert.equal(existsSync(join(done.worktree, "billing.mjs")), false);
  const [bc, cc] = await Promise.all([
    api("tasks/" + b.id + "/conversation"),
    api("tasks/" + done.id + "/conversation"),
  ]);
  assert.deepEqual(
    [...new Set(bc.items.map((x) => x.runId))],
    b.runs.map((x) => x.id),
  );
  assert.deepEqual(
    [...new Set(cc.items.map((x) => x.runId))],
    done.runs.map((x) => x.id),
  );
});

test("T08 provider validation, edit version, stale write and restart", async (t) => {
  const dir = temp(t);
  const { api, stop } = await start(t, dir, false);
  const path = "providers/local";
  const draft = {
    name: "本地开发",
    model: "sample",
    protocol: "anthropic",
    protocols: ["anthropic", "responses"],
    base: "http://127.0.0.1:8111/",
    version: 0,
  };
  const put = (fields, status = 200) =>
    api(path, { ...draft, ...fields }, status, "PUT");
  assert.equal((await put({ base: "https://" }, 400)).code, "INVALID_ENDPOINT");
  await put({ key: "reject-this-field" }, 400);
  await put({ catalogId: "codeproxy" }, 400);
  assert.deepEqual((await api("providers")).providers, []);
  const first = (await put({})).provider;
  assert.equal(first.base, "http://127.0.0.1:8111");
  assert.equal(first.version, 1);
  assert.deepEqual(first.protocols, ["anthropic", "responses"]);
  const edited = (await put({ model: "new-model", version: 1 })).provider;
  assert.equal(edited.version, 2);
  assert.equal((await put({ version: 1 }, 409)).code, "STALE_VERSION");
  await stop();
  const next = await start(t, dir, false);
  assert.deepEqual((await next.api("providers")).providers, [edited]);

  // A draft is enough to pin the version. Never start the CLI.
  const root = temp(t);
  const git = (...args) =>
    execFileSync("git", args, { cwd: root, windowsHide: true });
  git("init", "-b", "main");
  git(
    "-c",
    "user.name=Test",
    "-c",
    "user.email=test@example.invalid",
    "-c",
    "commit.gpgsign=false",
    "commit",
    "--allow-empty",
    "-m",
    "init",
  );
  const { project } = await next.api("projects", {
    root,
    version: 0,
    trusted: true,
  });
  const { task } = await next.api("projects/" + project.id + "/tasks", {
    version: project.version,
    goal: "pin channel",
    agent: "claude",
    provider: edited.id,
  });
  assert.equal(task.providerVersion, edited.version);
  assert.equal(task.model, "new-model");
  const codexTask = (await next.api("projects/" + project.id + "/tasks", {
    version: project.version,
    goal: "pin the same channel for Codex",
    agent: "codex",
    provider: edited.id,
  })).task;
  assert.equal(codexTask.provider, edited.id);
  assert.equal(codexTask.providerVersion, edited.version);
  const make = (body, status = 200) =>
    next.api(
      "projects/" + project.id + "/tasks",
      {
        version: project.version,
        goal: "model override",
        agent: "claude",
        provider: edited.id,
        ...body,
      },
      status,
    );
  for (const model of [
    "sk-forbidden",
    "--help",
    "",
    "bad model",
    "x".repeat(101),
    3,
  ])
    assert.equal((await make({ model }, 400)).code, "INVALID_MODEL");
  assert.equal(
    (await make({ provider: undefined, model: "other" }, 400)).code,
    "INVALID_MODEL",
  );
  const other = (await make({ model: "team/other:v2" })).task;
  assert.equal(other.model, "team/other:v2");
  assert.equal(other.providerVersion, task.providerVersion);
  assert.equal((await make({ providerVersion: 1 }, 409)).code, "STALE_VERSION");
  assert.deepEqual((await next.api("providers")).providers, [edited]);
  await next.api(
    path,
    { version: edited.version, models: ["sk-forbidden"] },
    400,
    "PUT",
  );
  await next.api(
    path,
    { version: edited.version, models: ["a", "a", "b"] },
    200,
    "PUT",
  );
  const cached = (await next.api("providers")).providers[0];
  assert.deepEqual(cached.models, ["a", "b"]);
  assert.deepEqual(cached.protocols, ["anthropic", "responses"]);
  const updated = (
    await next.api(
      path,
      {
        ...draft,
        name: "Updated",
        base: "http://127.0.0.1:8222",
        model: "",
        version: edited.version,
      },
      200,
      "PUT",
    )
  ).provider;
  assert.equal(updated.version, 3);
  assert.equal(updated.model, "");
  assert.equal((await make({}, 400)).code, "INVALID_MODEL");
  const fresh = (await make({ model: "choose-later" })).task;
  assert.equal(fresh.providerVersion, 3);
  assert.equal(
    (await next.api("tasks/" + fresh.id + "/provider")).provider.base,
    updated.base,
  );
  await next.stop();
  const again = await start(t, dir, false);
  assert.deepEqual((await again.api("providers")).providers, [updated]);
  assert.deepEqual(
    (await again.api("tasks/" + task.id + "/provider")).provider,
    edited,
  );
  assert.deepEqual(
    (await again.api("tasks/" + other.id + "/provider")).provider,
    edited,
  );
  assert.equal(
    (await again.api("tasks/" + other.id)).task.model,
    "team/other:v2",
  );
  assert.equal((await again.api("tasks/" + task.id)).task.model, "new-model");
});
