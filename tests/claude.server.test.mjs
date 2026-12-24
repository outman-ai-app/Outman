import { test } from "node:test";
import assert from "node:assert/strict";
import { join } from "node:path";
import { mkdirSync, readdirSync } from "node:fs";
import { createServer } from "node:http";
import { once } from "node:events";
import { start, temp } from "./fixtures/service.mjs";
import { register } from "./fixtures/projects.mjs";
import { binary } from "../packages/adapters/src/codex.ts";
import { claude } from "../packages/adapters/src/claude.ts";
import { fileURLToPath } from "node:url";

test("Claude counts final message usage once, including interrupted streams", async (t) => {
  const usage = [];
  await assert.rejects(
    claude(
      { cwd: temp(t), message: "test", signal: AbortSignal.timeout(5000) },
      { session() {}, text() {}, usage: (id, data) => usage.push([id, data]) },
      undefined,
      process.execPath,
      [
        fileURLToPath(new URL("./fixtures/claude.mjs", import.meta.url)),
        "--usage-replay",
      ],
    ),
    /CLAUDE_FAILED/,
  );
  assert.deepEqual(
    usage,
    ["first", "interrupted"].map((id) => [
      id,
      { input_tokens: 11, output_tokens: 7, cache_read_input_tokens: 2 },
    ]),
  );
});

const model = "claude-sonnet-4-6";
function answer(res, number) {
  res.writeHead(200, { "content-type": "text/event-stream" });
  function emit(type, fields = {}) {
    res.write(
      "event: " +
        type +
        "\ndata: " +
        JSON.stringify({ type, ...fields }) +
        "\n\n",
    );
  }
  emit("message_start", {
    message: {
      id: "msg_local_" + number,
      type: "message",
      role: "assistant",
      model,
      content: [],
      stop_reason: null,
      stop_sequence: null,
      usage: {
        input_tokens: 11,
        output_tokens: 1,
        cache_creation_input_tokens: 0,
        cache_read_input_tokens: 0,
      },
    },
  });
  emit("content_block_start", {
    index: 0,
    content_block: { type: "text", text: "" },
  });
  for (const text of ["本地", "回复" + number])
    emit("content_block_delta", {
      index: 0,
      delta: { type: "text_delta", text },
    });
  emit("content_block_stop", { index: 0 });
  emit("message_delta", {
    delta: { stop_reason: "end_turn", stop_sequence: null },
    usage: { output_tokens: 7 },
  });
  emit("message_stop");
  res.end();
}

for (const chat of [true, false])
  test(
    "Claude Code loopback: stream, usage and restart in " +
      (chat ? "chat" : "project"),
    { timeout: 65000 },
    async (t) => {
      if (!binary("claude")) return t.skip("Claude Code not installed");
      const dir = temp(t),
        home = join(dir, "用户 目录"),
        requests = [];
      mkdirSync(home);
      const env = {
        ...process.env,
        HOME: home,
        USERPROFILE: home,
        APPDATA: home,
        LOCALAPPDATA: home,
      };
      const server = createServer(async (req, res) => {
        if (req.method !== "POST" || req.url.split("?")[0] !== "/v1/messages")
          return res.writeHead(404).end();
        let body = "";
        req.setEncoding("utf8");
        for await (const piece of req) body += piece;
        const data = JSON.parse(body);
        if (!data.stream) return res.writeHead(400).end();
        requests.push(data);
        answer(res, requests.length);
      });
      t.after(() => {
        server.close();
        server.closeAllConnections();
      });
      server.listen(0, "127.0.0.1");
      await once(server, "listening");
      let app = await start(t, dir, false, 0, env);
      await app.api(
        "providers/local",
        {
          version: 0,
          name: "Local Claude",
          model,
          protocol: "anthropic",
          base: "http://127.0.0.1:" + server.address().port,
          options: { auth: "none" },
        },
        200,
        "PUT",
      );
      const project = chat ? null : await register(app.api, dir, "本机测试");
      const goal = "第一问",
        follow = "继续回答";
      let { task } = await app.api(
        chat ? "chats" : "projects/" + project.id + "/tasks",
        {
          version: project?.version ?? 0,
          goal,
          agent: "claude",
          provider: "local",
          providerVersion: 1,
        },
      );
      const path = "tasks/" + task.id;
      const expected = chat ? "answered" : "needs_review";
      for (const message of [goal, follow]) {
        if (message === follow) {
          await app.stop();
          app = await start(t, dir, false, 0, env);
        }
        await app.api(path + "/runs", { version: task.version, message });
        task = await app.until(task.id, expected, "failed", "check_failed");
        assert.equal(
          task.status,
          expected,
          JSON.stringify([task.runs.at(-1)?.error, requests.length]),
        );
      }
      assert.equal(requests.length, 2);
      for (const data of requests) assert.equal(data.model, model);
      if (chat) {
        assert.deepEqual(requests[0].messages, [
          { role: "user", content: goal },
        ]);
        assert.deepEqual(requests[1].messages, [
          ...requests[0].messages,
          { role: "assistant", content: "本地回复1" },
          { role: "user", content: follow },
        ]);
        assert.ok(!JSON.stringify(requests).includes(dir));
        assert.ok(requests.every((x) => !x.tools));
        assert.ok(!readdirSync(dir).some((x) => x.startsWith("chat-")));
      } else {
        assert.ok(task.runs[0].session);
        assert.equal(task.runs[0].session, task.runs[1].session);
        for (const value of [goal, "本地回复1", follow])
          assert.ok(JSON.stringify(requests[1].messages).includes(value));
      }
      const { items } = await app.api(path + "/conversation");
      assert.equal(items.map((x) => x.text).join(""), "本地回复1本地回复2");
      assert.equal((await app.api("usage?taskId=" + task.id)).rows.length, 2);
      for (const run of task.runs) {
        assert.equal(run.usage.length, 1);
        assert.equal(run.usage[0].raw.input_tokens, 11);
        assert.equal(run.usage[0].raw.output_tokens, 7);
      }
    },
  );
