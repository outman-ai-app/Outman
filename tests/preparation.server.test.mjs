import test from "node:test";
import assert from "node:assert/strict";
import { randomUUID } from "node:crypto";
import { createServer } from "node:http";
import { execFileSync } from "node:child_process";
import { once } from "node:events";
import { setTimeout as wait } from "node:timers/promises";
import { existsSync, readFileSync, writeFileSync, mkdirSync } from "node:fs";
import { join } from "node:path";
import { start, temp } from "./fixtures/service.mjs";
import { register, draft } from "./fixtures/projects.mjs";
import { binary } from "../packages/adapters/src/codex.ts";
import { streamResponse } from "./fixtures/responses.mjs";

const node = (script, timeout = 10000) => ({
  program: "node",
  args: ["-e", script],
  timeout,
});
async function setup(t) {
  const dir = temp(t);
  const home = join(dir, "test-codex");
  mkdirSync(home);
  writeFileSync(
    join(home, "config.toml"),
    "check_for_update_on_startup=false\n[features]\nplugins=false\n",
  );
  const server = await start(t, dir, false, 0, {
    ...process.env,
    AW_PREP_TEST: "not inherited",
    NODE_OPTIONS:
      "--import=" +
      new URL("./fixtures/isolated-codex.mjs", import.meta.url).href,
  });
  const { api } = server;
  let p = await register(api, dir, "准备 项目");
  const path = "projects/" + p.id + "/preparation";
  const save = async (steps) => {
    p = (await api(path, { version: p.version, confirmed: true, steps }))
      .project;
    return {
      projectVersion: p.version,
      confirmed: true,
      ids: p.preparation.map((s) => s.id),
    };
  };
  const create = async () => (await draft(api, p, "目标 & 不作为命令")).task;
  return { dir, p, server, api, path, save, create };
}
test("preparation: explicit scoped approval, ordering, isolated worktrees, live redaction and restart", async (t) => {
  const { dir, p, api, path, save, create, server } = await setup(t);
  const steps = [
    node(
      "if(process.env.AW_PREP_TEST)process.exit(8);require('fs').appendFileSync('prepared.txt',process.argv[1]);process.stdout.write('tok');setTimeout(()=>console.log('en=private'+'-value'),40);setTimeout(()=>process.exit(0),1500)",
    ),
    node("console.error(require('fs').readFileSync('prepared.txt','utf8'))"),
  ];
  steps[0].args.push("中文 & 空格");
  for (const invalid of [
    { confirmed: false },
    { steps: [{ ...steps[0], shell: true }] },
    { steps: [node("token=private")] },
    { steps: [{ ...steps[0], program: "cmd" }] },
  ])
    await api(
      path,
      { version: p.version, confirmed: true, steps, ...invalid },
      400,
    );
  const prep = await save(steps);
  const a = await create(),
    b = await create();
  const url = "tasks/" + a.id + "/prepare";
  const request = {
    version: a.version,
    preparation: prep,
    commandId: randomUUID(),
  };
  for (const fields of [
    { confirmed: false },
    { ids: prep.ids.slice().reverse() },
    { program: "node" },
  ])
    await api(url, { ...request, preparation: { ...prep, ...fields } }, 400);
  await api(url, { ...request, program: "node" }, 400);
  await api(
    url,
    { ...request, preparation: { ...prep, projectVersion: p.version } },
    409,
  );
  const file = join(a.worktree, "prepared.txt");
  assert.ok(!existsSync(file));
  const ack = await api(url, request);
  assert.deepEqual(await api(url, request), ack);
  let live = false;
  for (let i = 0; i < 100; i++) {
    const current = (await api("tasks/" + a.id)).task;
    assert.doesNotMatch(JSON.stringify(current), /private-value/);
    if (
      current.status === "preparing" &&
      current.preparation.steps[0].output.includes("[redacted]")
    ) {
      live = true;
      break;
    }
    await wait(60);
  }
  assert.ok(live);
  const done = await server.until(a.id, "draft");
  assert.equal(done.runs.length, 0);
  assert.equal(done.preparation.status, "passed");
  assert.doesNotMatch(JSON.stringify(done), /private-value/);
  assert.equal(done.preparation.steps[0].output.trim(), "[redacted]");
  assert.deepEqual(
    done.preparation.steps.map((s) => s.exitCode),
    [0, 0],
  );
  assert.match(done.preparation.steps[1].output, /中文 & 空格/);
  assert.equal(readFileSync(file, "utf8"), "中文 & 空格");
  for (const root of [p.root, b.worktree])
    assert.ok(!existsSync(join(root, "prepared.txt")));
  await server.stop();
  const reopened = await start(t, dir, false);
  assert.deepEqual(
    (await reopened.api("tasks/" + a.id)).task.preparation,
    done.preparation,
  );
  assert.deepEqual(await reopened.api(url, request), ack);
  assert.equal(readFileSync(file, "utf8"), "中文 & 空格");
});
test("preparation: fail fast, timeout, cancellation, capacity and retry invalidate old checks", async (t) => {
  const { api, save, create, server } = await setup(t);
  await api("scheduler", { version: 0, concurrency: 1 });
  let a = await create();
  const other = await create();
  const path = "tasks/" + a.id + "/";
  await api(path + "checks", { version: a.version });
  a = await server.until(a.id, "needs_review");
  for (const [spec, status] of [
    [node("process.exit(7)"), "failed"],
    [node("setInterval(()=>{},1000)", 1000), "timeout"],
    [
      {
        program: "C:\\missing-outman-preparation.exe",
        args: [],
        timeout: 4000,
      },
      "missing",
    ],
  ]) {
    const preparation = await save([spec, node("console.log('not executed')")]);
    await api(path + "prepare", { version: a.version, preparation });
    a = await server.until(a.id, "failed");
    assert.ok(a.reports[0].stale);
    assert.deepEqual(
      a.preparation.steps.map((s) => s.status),
      [status, "skipped"],
    );
  }
  const prep = await save([
    node("console.log('waiting');setInterval(()=>{},1000)", 30000),
  ]);
  const ack = await api(path + "prepare", {
    version: a.version,
    preparation: prep,
  });
  await api(
    "tasks/" + other.id + "/prepare",
    { version: other.version, preparation: prep },
    400,
  );
  await api(path + "checks", { version: ack.version }, 409);
  await api(
    path + "cancel-preparation",
    { version: ack.version, preparationId: randomUUID() },
    409,
  );
  for (let i = 0; i < 120; i++) {
    const state = (await api(path.slice(0, -1))).task;
    if (state.preparation.steps[0].output.includes("waiting")) break;
    assert.ok(i < 119);
    await wait(60);
  }
  await api(path + "cancel-preparation", {
    version: ack.version,
    preparationId: ack.preparationId,
  });
  a = await server.until(a.id, "cancelled");
  assert.equal(a.preparation.status, "cancelled");
  const changed = await save([node("console.log('ready')")]);
  await api(path + "prepare", { version: a.version, preparation: prep }, 409);
  await api(path + "prepare", { version: a.version, preparation: changed });
  a = await server.until(a.id, "draft");
  assert.equal(a.preparation.steps[0].output.trim(), "ready");
  assert.ok(a.reports[0].stale);
  assert.equal(a.runs.length, 0);
});
test("preparation: concurrent jobs have separate logs and restart never replays interrupted steps", async (t) => {
  const { dir, api, server, save, create } = await setup(t);
  const preparation = await save([
    node(
      "const id=require('path').basename(process.cwd());require('fs').appendFileSync('once.txt',id);console.log('started');setTimeout(()=>console.log(id),40);setTimeout(()=>{},12000)",
      20000,
    ),
    node("require('fs').writeFileSync('unexpected.txt','bad')"),
  ]);
  const a = await create(),
    b = await create();
  const tasks = [a, b];
  const requests = tasks.map((item) => ({
    commandId: randomUUID(),
    version: item.version,
    preparation,
  }));
  const acks = await Promise.all(
    tasks.map((item, i) => api("tasks/" + item.id + "/prepare", requests[i])),
  );
  for (let n = 0; n < 100; n++) {
    const { tasks: running } = await api("tasks");
    if (
      running.every(
        (item) =>
          item.status === "preparing" &&
          item.preparation.steps[0].output.includes(item.id),
      )
    ) {
      for (const item of running)
        assert.equal(
          item.preparation.steps[0].output.trim(),
          "started\n" + item.id,
        );
      break;
    }
    assert.ok(n < 99, "expected both trailing output lines during execution");
    await wait(100);
  }
  await api(
    "tasks/" + b.id + "/cancel-preparation",
    { version: acks[1].version, preparationId: acks[0].preparationId },
    409,
  );
  await api("tasks/" + b.id + "/cancel-preparation", {
    version: acks[1].version,
    preparationId: acks[1].preparationId,
  });
  await server.until(b.id, "cancelled");
  assert.equal((await api("tasks/" + a.id)).task.status, "preparing");
  const stopped = once(server.child, "exit");
  execFileSync(
    join(process.env.SystemRoot, "System32", "taskkill.exe"),
    ["/PID", String(server.child.pid), "/T", "/F"],
    { windowsHide: true },
  );
  await stopped;
  const reopened = await start(t, dir, false);
  for (const [i, item] of tasks.entries()) {
    const expected = i ? "cancelled" : "interrupted";
    const route = "tasks/" + item.id;
    const current = (await reopened.api(route)).task;
    assert.equal(current.status, expected);
    assert.equal(current.preparation.status, expected);
    assert.deepEqual(
      current.preparation.steps.map((step) => step.status),
      [expected, "skipped"],
    );
    assert.deepEqual(
      await reopened.api(route + "/prepare", requests[i]),
      acks[i],
    );
    assert.equal(
      readFileSync(join(item.worktree, "once.txt"), "utf8"),
      item.id,
    );
    assert.ok(!existsSync(join(item.worktree, "unexpected.txt")));
  }
});
test("preparation: only a successful approved first run reaches loopback Codex", async (t) => {
  if (!binary("codex")) return t.skip("Codex not installed");
  const { api, save, p, server } = await setup(t);
  let seen = 0,
    root,
    ready = false;
  const local = createServer(async (req, res) => {
    for await (const chunk of req) void chunk;
    seen++;
    ready = existsSync(join(root, "ready.txt"));
    streamResponse(res);
  });
  local.listen(0, "127.0.0.1");
  await once(local, "listening");
  t.after(() => local.close());
  await api(
    "providers/local",
    {
      version: 0,
      name: "Local",
      protocol: "responses",
      model: "gpt-6.3-astra",
      options: { auth: "none" },
      base: "http://127.0.0.1:" + local.address().port + "/v1",
    },
    200,
    "PUT",
  );
  for (const pass of [false, true]) {
    const preparation = await save([
      node(
        pass
          ? "require('fs').writeFileSync('ready.txt','ok')"
          : "process.exit(5)",
      ),
    ]);
    const { task } = await api("projects/" + p.id + "/tasks", {
      version: preparation.projectVersion,
      agent: "codex",
      goal: "local test",
      provider: "local",
    });
    root = task.worktree;
    const route = "tasks/" + task.id + "/runs";
    const body = { version: task.version, preparation };
    await api(
      route,
      { ...body, options: { permissionMode: "read-only" } },
      400,
    );
    await api(route, body);
    const done = await server.until(task.id, "failed", "needs_review");
    assert.equal(done.status, pass ? "needs_review" : "failed");
    assert.equal(done.preparation.status, pass ? "passed" : "failed");
    assert.equal(done.preparation.runId, done.runs[0].id);
    if (!pass) assert.equal(done.runs[0].error, "PREPARATION_FAILED");
    assert.equal(seen, pass ? 1 : 0);
    assert.equal(ready, pass);
  }
});
