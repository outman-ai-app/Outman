import { test } from "node:test";
import assert from "node:assert/strict";
import { join } from "node:path";
import {
  existsSync,
  mkdirSync,
  readdirSync,
  readFileSync,
  writeFileSync,
} from "node:fs";
import { streamResponse } from "./fixtures/responses.mjs";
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
function answer(res, number, tool) {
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
    content_block: tool
      ? {
          type: "tool_use",
          id: "toolu_local_" + number,
          name: tool.name,
          input: {},
        }
      : { type: "text", text: "" },
  });
  if (tool)
    emit("content_block_delta", {
      index: 0,
      delta: {
        type: "input_json_delta",
        partial_json: JSON.stringify(tool.input),
      },
    });
  else
    for (const text of ["本地", "回复" + number])
      emit("content_block_delta", {
        index: 0,
        delta: { type: "text_delta", text },
      });
  emit("content_block_stop", { index: 0 });
  emit("message_delta", {
    delta: { stop_reason: tool ? "tool_use" : "end_turn", stop_sequence: null },
    usage: { output_tokens: 7 },
  });
  emit("message_stop");
  res.end();
}

test(
  "T06 T07 installed Claude Code with loopback Write approval, refusal and resumed Read",
  { timeout: 100000 },
  async (t) => {
    if (!binary("claude")) return t.skip("Claude Code not installed");
    const dir = temp(t),
      home = join(dir, "临时配置");
    mkdirSync(home);
    const env = {
      ...process.env,
      HOME: home,
      USERPROFILE: home,
      APPDATA: home,
      LOCALAPPDATA: home,
    };
    let app = await start(t, dir, false, 0, env);
    const p = await register(app.api, dir, "文件审批");
    const calls = [];
    const marker = "OUTMAN-LOOPBACK-中文";
    let file;
    const endpoint = createServer(async (req, res) => {
      if (req.method !== "POST" || req.url.split("?")[0] !== "/v1/messages")
        return res.writeHead(404).end();
      let raw = "";
      req.setEncoding("utf8");
      for await (const part of req) raw += part;
      const data = JSON.parse(raw);
      if (!data.stream) return res.writeHead(400).end();
      const n = calls.push(data);
      answer(
        res,
        n,
        n === 1 || n === 3
          ? { name: "Write", input: { file_path: file, content: marker } }
          : n === 5
            ? { name: "Read", input: { file_path: file } }
            : undefined,
      );
    });
    endpoint.listen(0, "127.0.0.1");
    await once(endpoint, "listening");
    t.after(() => {
      endpoint.close();
      endpoint.closeAllConnections();
    });
    await app.api(
      "providers/local",
      {
        version: 0,
        name: "local",
        model,
        protocol: "anthropic",
        base: "http://127.0.0.1:" + endpoint.address().port,
        options: { auth: "none" },
      },
      200,
      "PUT",
    );
    let { task } = await app.api("projects/" + p.id + "/tasks", {
      version: p.version,
      goal: "write",
      agent: "claude",
      provider: "local",
    });
    const path = "tasks/" + task.id;
    file = join(task.worktree, "交接 文件.txt");
    for (const decision of ["deny", "allow", "read"]) {
      if (decision === "read") {
        await app.stop();
        app = await start(t, dir, false, 0, env);
      }
      await app.api(path + "/runs", {
        version: task.version,
        message: decision,
      });
      task = await app.until(
        task.id,
        "waiting_approval",
        "failed",
        "needs_review",
      );
      if (decision !== "read") {
        assert.equal(
          task.status,
          "waiting_approval",
          JSON.stringify([calls.length, task.log, task.runs.at(-1).error]),
        );
        assert.equal(existsSync(file), false);
        const a = task.approvals.at(-1);
        assert.match(a.summary, /Write.*交接 文件/);
        await app.api("approvals/" + a.id + "/decision", {
          taskId: task.id,
          runId: a.runId,
          native: a.native,
          version: task.version,
          decision,
        });
        task = await app.until(task.id, "needs_review", "failed");
      }
      assert.equal(task.status, "needs_review");
      const diff = await app.api(path + "/diff");
      if (decision === "deny") {
        assert.equal(existsSync(file), false);
        assert.deepEqual(diff.untracked, []);
      } else {
        assert.equal(readFileSync(file, "utf8"), marker);
        assert.match(diff.diff, /OUTMAN-LOOPBACK-中文/);
      }
    }
    assert.equal(calls.length, 6);
    assert.equal(new Set(task.runs.map((r) => r.session)).size, 1);
    assert.ok(task.runs[0].session);
    const read = calls[5].messages
      .at(-1)
      .content.find((i) => i.type === "tool_result");
    assert.equal(read.tool_use_id, "toolu_local_5");
    assert.ok(JSON.stringify(read.content).includes(marker));
    assert.equal((await app.api("usage?taskId=" + task.id)).rows.length, 6);
    assert.equal(existsSync(join(p.root, "交接 文件.txt")), false);
  },
);

test(
  "T07 installed Codex completes while Claude waits for isolated Write approval",
  { timeout: 75000 },
  async (t) => {
    if (!binary("claude") || !binary("codex"))
      return t.skip("Both CLIs required");
    const dir = temp(t),
      home = join(dir, "profile"),
      codex = join(home, "codex");
    mkdirSync(codex, { recursive: true });
    writeFileSync(
      join(codex, "config.toml"),
      "check_for_update_on_startup=false\n[features]\nplugins=false\n",
    );
    const { api, until } = await start(t, dir, false, 0, {
      ...process.env,
      HOME: home,
      USERPROFILE: home,
      APPDATA: home,
      LOCALAPPDATA: home,
      CODEX_HOME: codex,
      NODE_OPTIONS:
        "--import=" +
        new URL("./fixtures/child-isolation.mjs", import.meta.url).href,
      AW_SENTINEL: "synthetic",
    });
    const seen = [],
      pending = new Map();
    let file;
    const endpoint = createServer(async (req, res) => {
      const path = req.url.split("?")[0];
      if (
        req.method !== "POST" ||
        !["/v1/messages", "/v1/responses"].includes(path)
      )
        return res.writeHead(404).end();
      req.setEncoding("utf8");
      let body = "";
      for await (const chunk of req) body += chunk;
      const agent = path === "/v1/messages" ? "claude" : "codex";
      seen.push({ agent, body });
      if (seen.length === 3 && agent === "claude") return answer(res, 2);
      if (pending.has(agent)) return res.writeHead(409).end();
      pending.set(agent, res);
      // Hold both live requests until the test has checked the other task's state.
      if (pending.size === 2)
        answer(pending.get("claude"), 1, {
          name: "Write",
          input: { file_path: file, content: "only-claude" },
        });
    });
    endpoint.listen(0, "127.0.0.1");
    await once(endpoint, "listening");
    t.after(() => {
      endpoint.close();
      endpoint.closeAllConnections();
    });
    async function create(agent, protocol, name) {
      const p = await register(api, dir, name);
      const base = "http://127.0.0.1:" + endpoint.address().port;
      await api(
        "providers/" + agent,
        {
          version: 0,
          name,
          model: agent === "codex" ? "gpt-6.3-astra" : model,
          base,
          protocol,
          options: { auth: "none" },
        },
        200,
        "PUT",
      );
      return (
        await api("projects/" + p.id + "/tasks", {
          version: p.version,
          goal: "only-" + agent,
          agent,
          provider: agent,
        })
      ).task;
    }
    const a = await create("claude", "anthropic", "项目甲");
    const b = await create("codex", "responses", "项目乙");
    file = join(a.worktree, "parallel.txt");
    await Promise.all(
      [a, b].map((x) => api("tasks/" + x.id + "/runs", { version: x.version })),
    );
    const wait = await until(a.id, "waiting_approval", "failed");
    assert.equal(
      wait.status,
      "waiting_approval",
      JSON.stringify([wait.runs[0].error, seen.map((x) => x.agent)]),
    );
    assert.equal((await api("tasks/" + b.id)).task.status, "running");
    streamResponse(pending.get("codex"));
    const done = await until(b.id, "needs_review", "failed");
    assert.equal(done.status, "needs_review");
    assert.match(done.log.join(""), /local-ok/);
    assert.equal((await api("tasks/" + a.id)).task.status, "waiting_approval");
    assert.ok(!existsSync(file));
    const req = wait.approvals.at(-1);
    await api("approvals/" + req.id + "/decision", {
      taskId: a.id,
      runId: req.runId,
      native: req.native,
      decision: "allow",
      version: wait.version,
    });
    const after = await until(a.id, "needs_review", "failed");
    assert.equal(after.status, "needs_review");
    assert.equal(readFileSync(file, "utf8"), "only-claude");
    assert.ok(!existsSync(join(b.worktree, "parallel.txt")));
    assert.notEqual(after.runs[0].session, done.runs[0].session);
    assert.equal(seen.length, 3);
    for (const { agent, body } of seen) {
      assert.ok(body.includes("only-" + agent));
      assert.ok(
        !body.includes(agent === "codex" ? "only-claude" : "only-codex"),
      );
    }
    for (const task of [after, done]) {
      const { items } = await api("tasks/" + task.id + "/conversation");
      assert.ok(
        items.length && items.every((x) => x.runId === task.runs[0].id),
      );
      const text = items.map((x) => x.text).join("");
      assert.match(text, task === after ? /本地回复2/ : /local-ok/);
      assert.doesNotMatch(text, task === after ? /local-ok/ : /本地回复2/);
      const { rows } = await api("usage?taskId=" + task.id);
      assert.equal(rows.length, task === after ? 2 : 1);
      assert.ok(rows.every((x) => x.provider === task.agent));
    }
    assert.deepEqual((await api("tasks/" + b.id)).task.reports, done.reports);
    const launches = readFileSync(join(dir, "observed.txt"), "utf8")
      .trim()
      .split("\n");
    for (const name of ["claude.exe", "codex.exe"])
      assert.ok(launches.includes(name));
  },
);

for (const [chat, scheduled] of [[true,false],[false,false],[false,true]])
  test(
    "Claude Code loopback: stream, usage and restart in " +
      (chat ? "chat" : scheduled ? "scheduled project" : "project"),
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
        await app.api(path + "/runs", {
          version: task.version,
          ...(scheduled && message === goal ? {
            schedule: {id:"b".repeat(64),scope:0,network:false,children:false,roots:[],seconds:900,keep:100},
          } : {message}),
        });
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
      if (scheduled) {
        const names = requests[0].tools.map(x => x.name);
        assert.ok(names.includes("Read"),JSON.stringify(names));
        assert.ok(names.every(name => ["Read","Glob","Grep"].includes(name)), JSON.stringify(names));
        assert.equal(task.runs[0].schedule.scope,0);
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
