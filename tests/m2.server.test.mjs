import { test } from "node:test";
import assert from "node:assert/strict";
import { resolve } from "node:path";
import { temp } from "./fixtures/service.mjs";
import { delta, empty, normalize } from "../packages/core/src/cost.ts";
import {
  codex,
  binary,
  classifyCodexAuth,
  completeCodexCatalog,
  modelCapabilities,
  readModelCatalog,
} from "../packages/adapters/src/codex.ts";
const hooks = {
  text: () => {},
  session: () => {},
  approve: async () => false,
  usage: () => {},
};
test("Codex model list ignores unexpected fields and respects explicit tier availability", () => {
  const rows = modelCapabilities([
    null,
    { model: "bad id" },
    { model: "sk-sample" },
    {
      model: "limited",
      supportedReasoningEfforts: [
        { reasoningEffort: "low" },
        { reasoningEffort: "low" },
        { reasoningEffort: "future" },
      ],
      serviceTiers: [],
      additionalSpeedTiers: ["fast"],
    },
    {
      model: "advanced",
      supportedReasoningEfforts: [
        { reasoningEffort: "persistent" },
        { reasoningEffort: "max" },
        { reasoningEffort: "ultra" },
      ],
      serviceTiers: [{ id: "priority" }],
      description: "private",
    },
    { model: "legacy", additionalSpeedTiers: ["fast"] },
  ]);
  assert.deepEqual(rows, [
    { model: "limited", efforts: ["low"], fast: false },
    { model: "advanced", efforts: ["max", "ultra", "persistent"], fast: true },
    { model: "legacy", efforts: [], fast: true },
  ]);
});
test("A missing Astra entry is supplemented without overriding a CLI restriction", () => {
  const [astra] = completeCodexCatalog([]);
  assert.equal(astra.model, "gpt-6.3-astra");
  assert.deepEqual(astra.efforts, [
    "low",
    "medium",
    "high",
    "xhigh",
    "max",
    "ultra",
    "persistent",
  ]);
  const limited = [{ model: astra.model, efforts: ["low"], fast: false }];
  assert.deepEqual(completeCodexCatalog(limited), limited);
});
test("Codex model probe paginates offline, drops metadata, and creates no turns", async (t) => {
  const dir = temp(t);
  const models = await readModelCatalog(process.execPath, dir, [
    resolve("tests/fixtures/codex-catalog.mjs"),
  ]);
  assert.deepEqual(models, [
    { model: "first", efforts: ["medium"], fast: true },
    { model: "second", efforts: [], fast: false },
  ]);
});
test("Codex per-turn options and permission downgrade handling (simulated)", async (t) => {
  const cwd = temp(t);
  async function run(permissionMode, fault = "") {
    const plan = permissionMode === "read-only",
      data = [];
    let approvals = 0;
    await codex(
      {
        cwd,
        signal: new AbortController().signal,
        session: plan ? undefined : "session",
        message: "fixture",
        ...(fault === "schedule" ? {schedule:{scope:1,children:false,network:true,roots:["C:/Reference"]}}:{}),
        permissionMode,
        collaborationMode: plan ? "plan" : "default",
        fastMode: plan,
        reasoningEffort: "xhigh",
      },
      {
        ...hooks,
        text: (s) => data.push(s),
        approve: async () => {
          approvals++;
          return true;
        },
      },
      process.execPath,
      [resolve("tests/fixtures/codex-options.mjs"), permissionMode, fault],
    );
    assert.deepEqual(data, ["one"]);
    assert.equal(approvals, plan ? 0 : 1);
  }
  for (const mode of [
    "read-only",
    "workspace-write",
    "auto-review",
    "full-access",
  ])
    await run(mode);
  await run("workspace-write", "schedule");
  await assert.rejects(run("read-only", "tier"), /FAST_MODE_UNAVAILABLE/);
  await assert.rejects(
    run("read-only", "permission"),
    /PERMISSION_UNAVAILABLE/,
  );
  await assert.rejects(run("auto-review", "review"), /PERMISSION_UNAVAILABLE/);
});
test("Codex auth status is classified without exposing credential text", () => {
  assert.equal(
    classifyCodexAuth("Logged in with ChatGPT", "passed"),
    "chatgpt",
  );
  assert.equal(
    classifyCodexAuth("Logged in using API key", "passed"),
    "api_key",
  );
  assert.equal(classifyCodexAuth("Not logged in", "failed"), "signed_out");
  assert.equal(
    classifyCodexAuth("unexpected output sk-secret", "failed"),
    "unknown",
  );
});
test("T04 Codex stdio handshake, split UTF8, resume, decline, approve, usage, cancellation", async (t) => {
  const cwd = temp(t),
    args = [resolve("tests/fixtures/codex.mjs")];
  let session;
  for (const allow of [false, true]) {
    const activity = [];
    const data = [],
      controller = new AbortController();
    await codex(
      { cwd, signal: controller.signal, session, message: "test" },
      {
        ...hooks,
        activity: (...args) => activity.push(args),
        text: (s) => data.push(s),
        session: (s) => (session = s),
        approve: async () => allow,
        usage: (id, row) => data.push(row.inputTokens),
      },
      process.execPath,
      args,
    );
    assert.deepEqual(data, ["你好", allow ? "accept" : "decline", 100]);
    assert.deepEqual(
      activity,
      allow
        ? [
            ["start", "commandExecution", undefined, "exec1", undefined],
            ["output", "commandExecution", "hello", "exec1"],
            ["end", "commandExecution", undefined, "exec1", undefined],
            ["end", "fileChange", undefined, "file1", { files: [1, 2] }],
            ["end", "fileChange", undefined, "file2", { files: [2] }],
            ["end", "commandExecution", undefined, "exec2", { failed: true }],
          ]
        : [],
    );
    assert.equal(session, "thread-test");
  }
  const c = new AbortController();
  const late = [],
    output = [],
    ledger = empty();
  let at;
  await assert.rejects(
    codex(
      { cwd, signal: c.signal, message: "test" },
      {
        ...hooks,
        text: (value) => output.push(value),
        usage: (key, raw) =>
          late.push(delta(ledger, key, normalize(raw, true)).input),
        approve: () => {
          at = Date.now();
          c.abort();
          return new Promise(() => {});
        },
      },
      process.execPath,
      args,
    ),
    /INTERRUPTED/,
  );
  assert.ok(Date.now() - at >= 100);
  assert.deepEqual(late, [100, 50, 0, 0]);
  assert.deepEqual(output, ["你好"]);
});
test(
  "T04 installed Codex initialize only, no thread or model",
  { skip: !binary("codex") },
  async (t) => {
    await codex(
      { cwd: temp(t), signal: new AbortController().signal, message: "" },
      hooks,
      undefined,
      undefined,
      true,
    );
  },
);

test("T04 completed turns do not wait for a helper holding Codex pipes", async (t) => {
  await codex(
    { cwd: temp(t), signal: AbortSignal.timeout(2500), message: "edge" },
    hooks,
    process.execPath,
    [resolve("tests/fixtures/codex-edge.mjs"), "inherited-pipes"],
  );
});
test("T04 isolates Codex threads and turns, rejects stale approvals and fails closed", async (t) => {
  const cwd = temp(t),
    file = resolve("tests/fixtures/codex-edge.mjs");
  const run = (scenario, approve = async () => false) => {
    const text = [];
    const promise = codex(
      { cwd, signal: new AbortController().signal, message: "edge" },
      { ...hooks, text: (s) => text.push(s), approve },
      process.execPath,
      [file, scenario],
    );
    return { promise, text };
  };
  const cross = run("cross-thread");
  await cross.promise;
  assert.deepEqual(cross.text, ["SAFE"]);
  const denied = run("reject-hook", async () => {
    throw Error("dialog closed");
  });
  await denied.promise;
  assert.deepEqual(denied.text, ["SAFE"]);
  const final = run("final-only");
  await final.promise;
  assert.deepEqual(final.text, ["one", "two"]);
  const stale = run("cross-turn");
  await stale.promise;
  assert.deepEqual(stale.text, []);
  await assert.rejects(run("failed-turn").promise, /TURN_FAILED/);
});
