import test from "node:test";
import assert from "node:assert/strict";
import { join } from "node:path";
import {
  mkdirSync,
  appendFileSync,
  copyFileSync,
  writeFileSync,
  readFileSync,
} from "node:fs";
import { zstdCompressSync } from "node:zlib";
import { setTimeout as wait } from "node:timers/promises";
import { start, temp } from "./fixtures/service.mjs";
import { logs, seedLogs } from "./fixtures/usage.mjs";
import { combined } from "../packages/storage/src/usage-source.ts";
import { owner } from "../packages/core/src/usage-logs.ts";
async function read(api) {
  let response = await api("usage?logs=1&rescan=1");
  for (let i = 0; i < 80 && response.logs.scanning; i++) {
    await wait(150);
    response = await api("usage?logs=1");
  }
  assert.equal(response.logs.scanning, false);
  return response;
}
test("Usage logs: Codex cumulative and paired records, Zstandard archives, Claude duplicate fragments, append and immutable local ledger", async (t) => {
  const dir = temp(t),
    { file, meta, count, timestamp } = seedLogs(dir);
  const env = logs(dir),
    archive = join(env.CODEX_HOME, "archived_sessions");
  mkdirSync(archive);
  copyFileSync(file, join(archive, "rollout-example.jsonl"));
  writeFileSync(
    join(archive, "rollout-example.jsonl.zst"),
    zstdCompressSync(readFileSync(file)),
  );
  const extra = [
    meta("paired"),
    {
      type: "token_usage_record",
      timestamp,
      payload: {
        response_id: "response",
        usage: {
          input_tokens: 100,
          output_tokens: 10,
          cached_input_tokens: 50,
        },
      },
    },
    count(100),
  ];
  writeFileSync(
    join(archive, "rollout-paired.jsonl"),
    extra.map((v) => JSON.stringify(v)).join("\n"),
  );
  const { api } = await start(t, dir, false, 0, { ...process.env, ...env });
  const before = await api("usage");
  assert.equal(before.rows.length, 0);
  const first = await read(api);
  assert.equal(first.logs.files, 6);
  assert.equal(first.rows.length, 5);
  assert.equal(first.micros, null);
  assert.equal(first.missing, 5);
  assert.doesNotMatch(
    JSON.stringify(first),
    /personal chat|registered|codex-home|claude-home|AW 测试/,
  );
  assert.deepEqual(first.rows.find((r) => r.agent === "claude").units, {
    input: 35,
    read: 50,
    write: 10,
    output: 5,
  });
  assert.deepEqual(
    first.rows.filter((r) => r.model === "Codex").map((r) => r.units),
    Array(2).fill({ input: 50, output: 10, read: 50, write: 0 }),
  );
  appendFileSync(file, JSON.stringify(count(300)) + '\n{"type":');
  const next = await read(api);
  assert.equal(next.rows.length, 6);
  assert.equal(next.logs.bad, 1);
  assert.deepEqual((await read(api)).rows, next.rows);
  assert.deepEqual(await api("usage"), before);
  assert.equal((await api("inbox")).today.micros, null);
});
test("Owned sessions, including deleted chat ledger entries, are excluded from external usage", () => {
  const snapshot = {
    rows: ["deleted", "current", "external", "unreported"].map((session) => ({
      session: owner("codex", session),
      at: "b",
    })),
  };
  const data = combined(
    snapshot,
    [
      {
        agent: "codex",
        projectId: "chat",
        id: "codex/chat/deleted/abc",
        units: { input: 1 },
        at: "a",
      },
      {
        agent: "codex",
        id: "local",
        runId: "known",
        at: "a",
        units: { output: 1 },
      },
      {
        agent: "codex",
        id: "codex/chat/unreported/key",
        runId: "missing",
        at: "a",
        units: null,
      },
    ],
    [
      {
        agent: "codex",
        runs: [
          { session: "current", id: "known" },
          { session: "unreported", id: "missing" },
        ],
      },
    ],
    [],
  );
  assert.equal(data.logs.excluded, 2);
  assert.equal(data.logs.added, 2);
  assert.deepEqual(
    data.entries.filter((e) => e.external).map((e) => e.taskId),
    ["external", "unreported"].map((s) => "log-" + owner("codex", s)),
  );
});
test("Out-of-order Claude fragments, interleaved and unmatched Codex usage reports", async (t) => {
  const dir = temp(t),
    { file, meta, count, timestamp, claude } = seedLogs(dir);
  const response = (n, id) => ({
    timestamp,
    type: "token_usage_record",
    payload: {
      response_id: id,
      usage: count(n).payload.info.total_token_usage,
    },
  });
  const ctx = (turn_id) => ({
    type: "turn_context",
    payload: { turn_id, model: "paired" },
  });
  writeFileSync(
    file,
    [
      meta("session"),
      ctx("a"),
      response(100, "r1"),
      response(100, "r1"),
      response(200, "r2"),
      count(300),
      response(100, "r3"),
      count(350),
      ctx("b"),
      count(450),
      response(100, "r4"),
      ctx("c"),
      response(100, "r5"),
      ctx("d"),
      count(550),
    ]
      .map((v) => JSON.stringify(v))
      .join("\n"),
  );
  const chat = join(claude, "sample.jsonl");
  const fragment = JSON.parse(readFileSync(chat, "utf8").split("\n")[0]);
  fragment.message.usage.output_tokens = 1;
  appendFileSync(chat, JSON.stringify(fragment) + "\n");
  const { api } = await start(t, dir, false, 0, {
    ...process.env,
    ...logs(dir),
  });
  const { rows } = await read(api);
  assert.equal(rows.find((r) => r.agent === "claude").units.output, 5);
  assert.deepEqual(
    rows.filter((r) => r.model === "paired").map((r) => r.units.output),
    [10, 20, 10, 5, 10, 10, 10],
  );
});
test("Demo ignores log access even when requested", async (t) => {
  const dir = temp(t);
  seedLogs(dir);
  const { api } = await start(t, dir, true, 0, {
    ...process.env,
    ...logs(dir),
  });
  assert.deepEqual(await api("usage?logs=1"), await api("usage"));
});
