import { test } from "node:test";
import assert from "node:assert/strict";
import { resolve } from "node:path";
import { temp } from "./fixtures/service.mjs";
import { codex, binary } from "../packages/adapters/src/codex.ts";
const hooks = {
  text: () => {},
  session: () => {},
  approve: async () => false,
  usage: () => {},
};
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
            ["start", "commandExecution", undefined, "exec1"],
            ["output", "commandExecution", "hello", "exec1"],
            ["end", "commandExecution", undefined, "exec1"],
          ]
        : [],
    );
    assert.equal(session, "thread-test");
  }
  const c = new AbortController();
  let at;
  await assert.rejects(
    codex(
      { cwd, signal: c.signal, message: "test" },
      {
        ...hooks,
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
