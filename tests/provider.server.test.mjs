import { streamResponse } from "./fixtures/responses.mjs";
import { chatBody, chatStream } from "../packages/adapters/src/chat.ts";
import { register } from "./fixtures/projects.mjs";
import { test } from "node:test";
import assert from "node:assert/strict";
import { mkdtemp, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { randomUUID } from "node:crypto";
import { createServer } from "node:http";
import { once } from "node:events";
import { createInterface } from "node:readline";
import {
  inspectProvider,
  runGateway,
  billedUsage,
  settings,
  resolveRoute,
} from "../packages/adapters/src/provider.ts";
import { start, temp } from "./fixtures/service.mjs";
import { mkdirSync, writeFileSync, readFileSync, readdirSync } from "node:fs";
import { join } from "node:path";
import { codex, binary } from "../packages/adapters/src/codex.ts";
async function local(t, handler) {
  const server = createServer(handler);
  server.listen(0, "127.0.0.1");
  await once(server, "listening");
  t.after(() => {
    server.close();
    server.closeAllConnections();
  });
  return "http://127.0.0.1:" + server.address().port;
}
test("T08 provider checks use only private frames and same-origin, read-only requests", async (t) => {
  const dir = temp(t),
    app = await start(t, dir, false);
  const key = randomUUID(),
    extra = randomUUID(),
    calls = [];
  const base = await local(t, (req, res) => {
    calls.push([
      req.method,
      req.url,
      req.headers.authorization,
      req.headers["x-team"],
    ]);
    if (req.url === "/v1/models")
      res.end(
        JSON.stringify({
          data: [{ id: "sample" }, { id: key }, { id: "sample" }],
        }),
      );
    else if (req.url === "/api/user/self")
      res.end(JSON.stringify({ data: { balance: 3.25, currency: "USD" } }));
    else if (req.url === "/quota")
      res.end(
        JSON.stringify({
          account: { remaining: 80, limit: 100 },
          windows: [{ name: "Weekly", used: 7, total: 10 }],
        }),
      );
    else res.writeHead(404).end();
  });
  const options = {
    headerNames: "X-Team",
    balance: "auto",
    quota: "v1",
    quotaUrl: base + "/quota",
  };
  const profile = { protocol: "responses", base: base + "/v1", options };
  const lines = createInterface({ input: app.child.stdout });
  const id = randomUUID();
  const reply = once(lines, "line", { signal: AbortSignal.timeout(10000) });
  app.child.stdin.write(
    JSON.stringify({
      id,
      key: JSON.stringify([key, extra]),
      inspect: { ...profile, kind: "responses" },
    }) + "\n",
  );
  const frame = JSON.parse((await reply)[0]);
  assert.equal(frame.id, id);
  assert.deepEqual(frame.inspection, {
    models: ["sample"],
    modelError: "",
    balance: "3.25 USD",
    balanceError: "",
    quota: "80 / 100 · Weekly 3 / 10",
    quotaError: "",
  });
  assert.equal(calls.length, 4);
  assert.ok(
    calls.every(
      ([verb, , auth, h]) =>
        verb === "GET" && auth === "Bearer " + key && h === extra,
    ),
  );
  const save = { ...profile, name: "sample", model: "sample", version: 0 };
  for (const bad of [
    { apiKey: key },
    { headers: { token: key } },
    { headerNames: "Host" },
    { headerNames: "X-Api-Key" },
    { headerNames: "X-Id,x-id" },
    { quotaUrl: "https://example.invalid/quota" },
    { chat: "http://example.com" },
  ])
    await app.api("providers/sample", { ...save, options: bad }, 400, "PUT");
  const { provider } = await app.api("providers/sample", save, 200, "PUT");
  assert.equal(provider.options.quotaUrl, options.quotaUrl);
  assert.equal(provider.protocol, "responses");
  await app.stop();
  assert.equal(app.child.exitCode, 0);
  const next = await start(t, dir, false);
  assert.deepEqual((await next.api("providers")).providers, [provider]);
  await next.stop();
  assert.equal(next.child.exitCode, 0);
  for (const name of readdirSync(dir, { withFileTypes: true }).filter((f) =>
    f.isFile(),
  )) {
    const data = readFileSync(join(dir, name.name));
    assert.ok(!data.includes(key) && !data.includes(extra));
  }
});
test("T08 both Agent routes isolate keys, models, extra headers, paths and redirects", async (t) => {
  const calls = [];
  const base = await local(t, async (req, res) => {
    let text = "";
    for await (const c of req) text += c;
    calls.push([
      req.url,
      req.headers.authorization ?? req.headers["x-api-key"],
      req.headers["x-team"],
      JSON.parse(text).model,
    ]);
    res.end("done");
  });
  const secret = randomUUID(),
    extra = randomUUID();
  for (const protocol of ["anthropic", "responses"]) {
    const g = await runGateway(
      { base: base + "/v1", protocol, options: { headerNames: "X-Team" } },
      JSON.stringify([secret, extra]),
      new AbortController().signal,
    );
    try {
      const path = protocol === "responses" ? "/responses" : "/v1/messages";
      const headers =
        protocol === "responses"
          ? { authorization: "Bearer " + g.key }
          : { "x-api-key": g.key };
      const args = { method: "POST", body: JSON.stringify({ model: "demo" }) };
      assert.equal((await fetch(g.base + path, args)).status, 403);
      assert.equal(
        (await fetch(g.base + "/other", { ...args, headers })).status,
        403,
      );
      assert.equal(
        await (await fetch(g.base + path, { ...args, headers })).text(),
        "done",
      );
    } finally {
      g.close();
    }
  }
  assert.deepEqual(calls, [
    ["/v1/messages", secret, extra, "demo"],
    ["/v1/responses", "Bearer " + secret, extra, "demo"],
  ]);
  let requests = 0;
  const redirect = await local(t, (_, res) => {
    requests++;
    res.writeHead(307, { location: base }).end();
  });
  assert.equal(
    (
      await inspectProvider(
        { protocol: "chat", base: redirect },
        secret,
        "chat",
      )
    ).modelError,
    "PROVIDER_ERROR",
  );
  assert.equal(requests, 1);
  assert.equal(calls.length, 2);
});
test("T08 metadata errors, protocol URL inference and optional auth", async (t) => {
  const base = await local(t, (req, res) => {
    if (req.url === "/v1beta/models" && !req.headers.authorization)
      return res.end(
        JSON.stringify({ models: [{ name: "models/gemini-test" }] }),
      );
    res.writeHead(Number(req.url.split("/")[1])).end();
  });
  assert.deepEqual(
    (
      await inspectProvider(
        { protocol: "gemini", base, options: { auth: "none" } },
        "",
        "gemini",
      )
    ).models,
    ["gemini-test"],
  );
  for (const [code, error] of [
    [401, "INVALID_KEY"],
    [403, "FORBIDDEN"],
    [402, "INSUFFICIENT_FUNDS"],
    [429, "RATE_LIMIT"],
  ]) {
    assert.equal(
      (
        await inspectProvider(
          { protocol: "chat", base: base + "/" + code },
          randomUUID(),
          "chat",
        )
      ).modelError,
      error,
    );
  }
  assert.throws(() => settings(base, { balanceUrl: base + "?x=y" }));
  assert.equal(
    resolveRoute({
      protocol: "responses",
      base,
      options: { responses: base + "/api" },
    }).url,
    base + "/api",
  );
});
test("T08 model list 403 does not decide Responses access", async (t) => {
  const key = randomUUID();
  const calls = [];
  const base = await local(t, async (req, res) => {
    calls.push(req.method + " " + req.url);
    if (req.headers.authorization !== "Bearer " + key)
      return res.writeHead(401).end();
    if (req.url === "/v1/models")
      return res.writeHead(403).end(JSON.stringify({ error: key }));
    let body = "";
    for await (const chunk of req) body += chunk;
    if (
      req.url !== "/v1/responses" ||
      JSON.parse(body).model !== "sample-model"
    )
      return res.writeHead(400).end();
    res.end("ok");
  });
  const profile = {
    base: base + "/v1",
    protocol: "responses",
    options: { auth: "auto" },
  };
  const result = await inspectProvider(profile, key, "responses");
  assert.equal(result.modelError, "FORBIDDEN");
  assert.deepEqual(result.models, []);
  assert.ok(!JSON.stringify(result).includes(key));
  assert.deepEqual(calls, ["GET /v1/models"]);
  const gateway = await runGateway(profile, key, AbortSignal.timeout(5000));
  try {
    const response = await fetch(gateway.base + "/responses", {
      method: "POST",
      headers: { authorization: "Bearer " + gateway.key },
      body: JSON.stringify({ model: "sample-model", input: "local test" }),
    });
    assert.equal(await response.text(), "ok");
    assert.deepEqual(calls, ["GET /v1/models", "POST /v1/responses"]);
  } finally {
    gateway.close();
  }
});
test("T08 installed Codex accepts a run-local Responses provider at initialize only", async (t) => {
  if (!binary("codex")) return t.skip("Codex not installed");
  const input = {
    cwd: temp(t),
    gateway: { base: "http://127.0.0.1:1", key: randomUUID() },
    message: "",
    signal: AbortSignal.timeout(20000),
  };
  await codex(input, {}, undefined, undefined, true);
});

test(
  "T08 real Codex streams and resumes local Responses after a denied model list and runs a read-only schedule",
  { timeout: 30000 },
  async (t) => {
    const exe = binary("codex");
    if (!exe) return t.skip("Codex not installed");
    const key = randomUUID(),
      calls = [];
    const base = await local(t, async (req, res) => {
      calls.push([
        req.method,
        req.url,
        req.headers.authorization === "Bearer " + key,
      ]);
      if (req.url === "/v1/models") return res.writeHead(403).end();
      if (
        req.url !== "/v1/responses" ||
        req.headers.authorization !== "Bearer " + key
      )
        return res.writeHead(401).end();
      let body = "";
      for await (const part of req) body += part;
      const payload = JSON.parse(body);
      if (payload.model !== "sample-model") return res.writeHead(400).end();
      streamResponse(res);
    });
    const profile = {
      base: base + "/v1",
      protocol: "responses",
      options: { auth: "auto" },
    };
    assert.equal(
      (await inspectProvider(profile, key, "responses")).modelError,
      "FORBIDDEN",
    );
    const signal = AbortSignal.timeout(26000);
    const { env } = await import("../packages/adapters/src/index.ts");
    const cwd = await mkdtemp(join(tmpdir(), "Outman-CLI-work-"));
    const home = await mkdtemp(join(tmpdir(), "Outman-CLI-home-"));
    t.after(async () => {
      // Windows can hold the work directory briefly after CLI shutdown.
      await Promise.all(
        [cwd, home].map((dir) =>
          rm(dir, {
            recursive: true,
            force: true,
            maxRetries: 12,
            retryDelay: 100,
          }),
        ),
      );
    });
    const old = env.CODEX_HOME;
    const allowed = env.GIT_ALLOW_PROTOCOL;
    // Keep optional Git helpers and external tools out of this local API test.
    env.GIT_ALLOW_PROTOCOL = "file";
    env.CODEX_HOME = home;
    let session;
    try {
      for (const message of ["Return local-ok", "Repeat your answer", "Scheduled read"]) {
        const scheduled = message === "Scheduled read";
        if (scheduled) session = undefined;
        let text = "";
        const gateway = await runGateway(profile, key, signal);
        try {
          await codex(
            {
              cwd,
              gateway,
              model: "sample-model",
              message,
              session,
              ...(scheduled ? {
                permissionMode: "read-only", collaborationMode: "default", fastMode: false,
                schedule: { id:"a".repeat(64), scope:0, network:false, children:false, roots:[], seconds:900, keep:100 },
              } : {}),
              signal,
            },
            {
              text: (s) => (text += s),
              session(id) {
                if (session) assert.equal(id, session);
                session = id;
              },
              approve: async () => false,
              usage() {},
            },
            exe,
            [
              "app-server",
              "--listen",
              "stdio://",
              "-c",
              "features.plugins=false",
              "-c",
              "check_for_update_on_startup=false",
            ],
          );
        } finally {
          gateway.close();
        }
        assert.ok(session);
        assert.equal(text, "local-ok");
      }
      assert.deepEqual(calls, [
        ["GET", "/v1/models", true],
        ["POST", "/v1/responses", true],
        ["POST", "/v1/responses", true],
        ["POST", "/v1/responses", true],
      ]);
    } finally {
      if (allowed === undefined) delete env.GIT_ALLOW_PROTOCOL;
      else env.GIT_ALLOW_PROTOCOL = allowed;
      if (old === undefined) delete env.CODEX_HOME;
      else env.CODEX_HOME = old;
    }
  },
);

test("T09 only explicit matched USD charges may be applied, once", async (t) => {
  const units = { input_tokens: 12, output_tokens: 3 };
  for (const missing of [
    { cost: 2 },
    { actual_cost_usd: -1 },
    { billed_cost_usd: "" },
    { billed_cost_usd: 1e38 },
  ])
    assert.equal(billedUsage({ ...units, ...missing }), undefined);
  assert.deepEqual(billedUsage({ ...units, actual_cost_usd: 0 }), {
    input: 12,
    output: 3,
    micros: 0,
  });
  const base = await local(t, (_req, res) => {
    res.writeHead(200, { "content-type": "text/event-stream" });
    res.write('data: {"type":"response.comp');
    res.end(
      'leted","response":{"usage":{"input_tokens":12,"output_tokens":3,"billed_cost_usd":"0.000100"}}}\n\n',
    );
  });
  const gateway = await runGateway(
    { base, protocol: "responses", options: { auth: "none" } },
    "",
    new AbortController().signal,
  );
  try {
    const run = async () => {
      const res = await fetch(gateway.base + "/responses", {
        method: "POST",
        headers: { Authorization: "Bearer " + gateway.key },
        body: "{}",
      });
      assert.equal(res.status, 200);
      await res.text();
    };
    await run();
    assert.equal(gateway.takeBill(12, 4), undefined);
    assert.equal(gateway.takeBill(12, 3), undefined);
    await run();
    assert.equal(gateway.takeBill(12, 3), 100);
    assert.equal(gateway.takeBill(12, 3), undefined);
    await Promise.all([run(), run()]);
    assert.equal(gateway.takeReceipt(12, 3), undefined);
  } finally {
    gateway.close();
  }
});
test(
  "T09 T12 late USD statement matches a unique response and preserves estimates across restart",
  { timeout: 60000 },
  async (t) => {
    if (!binary("codex")) return t.skip("Codex not installed");
    const dir = temp(t);
    const home = join(dir, "test-codex");
    mkdirSync(home);
    writeFileSync(
      join(home, "config.toml"),
      "check_for_update_on_startup=false\n[features]\nplugins=false\n",
    );
    const preload = new URL("./fixtures/isolated-codex.mjs", import.meta.url);
    const env = { ...process.env, NODE_OPTIONS: "--import=" + preload.href };
    const app = await start(t, dir, false, 0, env);
    const { api, until } = app;
    const upstream = ["resp_" + randomUUID(), "resp_" + randomUUID()];
    let requests = 0;
    const base = await local(t, (req, res) => {
      req.resume();
      streamResponse(res, upstream[requests++], {
        input_tokens: 10000,
        input_tokens_details: { cached_tokens: 4000 },
        output_tokens: 2000,
        total_tokens: 12000,
      });
    });
    const project = await register(api, dir, "billing");
    await api(
      "providers/sample",
      {
        name: "test",
        base,
        model: "local",
        version: 0,
        protocol: "responses",
        options: { auth: "none" },
      },
      200,
      "PUT",
    );
    const { task } = await api("projects/" + project.id + "/tasks", {
      version: project.version,
      goal: "Return local-ok",
      checkIds: [],
      agent: "codex",
      provider: "sample",
      model: "local",
      confirmed: true,
    });
    const path = "tasks/" + task.id;
    const { task: priced } = await api(
      path + "/budget",
      {
        version: task.version,
        task: 75000,
        price: {
          rates: { input: 2000000, read: 500000, write: 0, output: 8000000 },
        },
      },
      200,
      "PUT",
    );
    async function send(previous) {
      await api(path + "/runs", {
        version: previous.version,
        message: "Return local-ok",
      });
      const result = await until(task.id, "needs_review", "failed");
      assert.equal(result.status, "needs_review");
      return result;
    }
    const first = await send(priced);
    const original = await api("usage");
    assert.equal(original.micros, 30000);
    assert.equal(original.billing, "not_connected");
    assert.match(original.rows[0].requestHash, /^[a-f0-9]{64}$/);
    assert.ok(!JSON.stringify(original).includes(upstream[0]));
    const bill = {
      commandId: randomUUID(),
      version: first.version,
      confirmed: true,
      taskId: task.id,
      runId: first.runs[0].id,
      provider: "sample",
      providerVersion: 1,
      billLineId: "line_" + randomUUID(),
      responseId: upstream[0],
      inputTokens: 10000,
      outputTokens: 2000,
      micros: 27000,
      currency: "USD",
    };
    const endpoint = "usage/reconcile";
    for (const bad of [
      { confirmed: false },
      { currency: "CNY" },
      { micros: -1 },
      { micros: 1.5 },
      { responseId: "" },
      { billLineId: "" },
      { responseId: "missing" },
      { inputTokens: 6000 },
      { outputTokens: 1999 },
      { provider: "other" },
      { providerVersion: 2 },
      { taskId: "other" },
      { runId: "other" },
    ]) {
      await api(endpoint, { ...bill, ...bad }, 400);
    }
    await api(endpoint, { ...bill, version: 0 }, 409);
    assert.equal((await api("usage")).micros, 30000);
    const answer = await api(endpoint, bill);
    assert.deepEqual(answer, {
      estimate: 30000,
      paid: 27000,
      difference: -3000,
      reconciledAt: answer.reconciledAt,
    });
    assert.ok(Date.parse(answer.reconciledAt));
    assert.deepEqual(await api(endpoint, bill), answer);
    assert.deepEqual(
      await api(endpoint, { ...bill, commandId: randomUUID() }),
      answer,
    );
    for (const bad of [{ micros: 0 }, { billLineId: "replacement" }])
      assert.equal(
        (await api(endpoint, { ...bill, ...bad, commandId: randomUUID() }, 409))
          .code,
        "BILL_CONFLICT",
      );
    const second = await send(first);
    const late = {
      ...bill,
      commandId: randomUUID(),
      version: second.version,
      responseId: upstream[1],
      runId: second.runs[1].id,
      micros: 50000,
    };
    assert.equal((await api(endpoint, late, 409)).code, "BILL_CONFLICT");
    const finalBill = { ...late, billLineId: "line_" + randomUUID() };
    assert.equal((await api(endpoint, finalBill)).difference, 20000);
    assert.equal((await api(path)).task.status, "needs_review");
    assert.equal(
      (
        await api(
          path + "/runs",
          { version: second.version, message: "blocked" },
          409,
        )
      ).code,
      "BUDGET_BLOCKED",
    );
    assert.equal(requests, 2);
    await app.stop();
    const restarted = await start(t, dir, false, 0, env);
    assert.deepEqual(await restarted.api(endpoint, bill), answer);
    const saved = await restarted.api("usage");
    assert.equal(saved.micros, 77000);
    assert.equal(saved.rows[0].at, original.rows[0].at);
    assert.deepEqual(
      saved.rows.map((e) => [e.estimate, e.paid]),
      [
        [30000, 27000],
        [30000, 50000],
      ],
    );
    assert.ok(!JSON.stringify(saved).includes(bill.billLineId));
    const { lastEventSeq } = await restarted.api("tasks");
    const stream = await fetch(restarted.url + "events?after=0", {
      headers: restarted.headers,
      signal: AbortSignal.timeout(5000),
    });
    let text = "";
    for await (const chunk of stream.body.pipeThrough(
      new TextDecoderStream(),
    )) {
      text += chunk;
      if (text.includes("id: " + lastEventSeq + "\n") && text.endsWith("\n\n"))
        break;
    }
    const events = [...text.matchAll(/^data: (.+)$/gm)].map((m) =>
      JSON.parse(m[1]),
    );
    assert.equal(events.filter((e) => e.type === "usage.reconciled").length, 2);
    assert.equal(events.filter((e) => e.type === "budget.alert").length, 1);
  },
);
test("T08 run gateway reports stable HTTP and split SSE errors without storing diagnostics", async (t) => {
  const secret = randomUUID();
  let status = 401;
  const base = await local(t, (req, res) => {
    if (status !== 200) return res.writeHead(status).end(secret);
    res.writeHead(200, { "content-type": "text/event-stream" });
    res.write('data: {"type":"response.fa');
    setTimeout(
      () =>
        res.end(
          'iled","response":{"error":{"code":"model_not_found","message":"' +
            secret +
            '"}}}\n\n',
        ),
      20,
    );
  });
  const gateway = await runGateway(
    { base, protocol: "responses" },
    secret,
    AbortSignal.timeout(5000),
  );
  try {
    for (const [code, expected] of [
      [401, "INVALID_KEY"],
      [403, "FORBIDDEN"],
      [429, "RATE_LIMIT"],
      [402, "INSUFFICIENT_FUNDS"],
      [400, "REQUEST_REJECTED"],
      [200, "MODEL_UNAVAILABLE"],
    ]) {
      status = code;
      const result = await fetch(gateway.base + "/responses", {
        method: "POST",
        headers: { authorization: "Bearer " + gateway.key },
        body: "{}",
      });
      const text = await result.text();
      if (code !== 200) assert.ok(!text.includes(secret));
      else assert.match(text, /response.failed/);
      assert.equal(gateway.failure, expected);
    }
  } finally {
    gateway.close();
  }
});

test("Chat stream preserves split text and rejects tools on both protocols", async () => {
  const messages = [{ role: "user", content: "你好" }];
  const payload = JSON.parse(chatBody({ model: "example", messages }, true));
  assert.deepEqual(payload.messages, messages);
  assert.equal(payload.tools, undefined);
  async function stream(anthropic, data) {
    const transform = chatStream(anthropic);
    const wire = Buffer.from("data: " + JSON.stringify(data) + "\r\n\r\n");
    for (const byte of wire) transform.write(Buffer.from([byte]));
    transform.end();
    let result = "";
    for await (const chunk of transform) result += chunk.toString();
    return result;
  }
  assert.match(
    await stream(true, {
      type: "content_block_delta",
      delta: { type: "text_delta", text: "你好" },
    }),
    /你好/,
  );
  assert.match(
    await stream(false, { type: "response.output_text.delta", delta: "你好" }),
    /你好/,
  );
  assert.equal(
    await stream(false, { type: "response.metadata", value: "ignore" }),
    "",
  );
  assert.equal(
    await stream(false, {
      type: "response.output_item.done",
      item: { type: "metadata" },
    }),
    "",
  );
  await assert.rejects(
    stream(false, { type: "response.function_call_arguments.delta" }),
    /CHAT_TOOL_BLOCKED/,
  );
  await assert.rejects(
    stream(false, { type: "response.completed", response: { output: {} } }),
    /CHAT_PROTOCOL/,
  );
  await assert.rejects(
    stream(true, {
      type: "content_block_start",
      content_block: { type: "tool_use" },
    }),
    /CHAT_TOOL_BLOCKED/,
  );
  await assert.rejects(
    stream(false, {
      type: "response.completed",
      response: { output: [{ type: "custom_tool_call" }] },
    }),
    /CHAT_TOOL_BLOCKED/,
  );
});
test(
  "Chat without Git: real CLI, text-only history, restart, cost and project restrictions",
  { timeout: 60000 },
  async (t) => {
    if (!binary("codex")) return t.skip("Codex not installed");
    const dir = temp(t),
      requests = [];
    const base = await local(t, async (req, res) => {
      let body = "";
      for await (const c of req) body += c;
      requests.push(JSON.parse(body));
      if (requests.length === 3) {
        res.writeHead(200, { "content-type": "text/event-stream" });
        res.end(
          'data: {"type":"response.output_item.done","item":{"type":"function_call","name":"unknown"}}\n\n',
        );
        return;
      }
      streamResponse(res);
    });
    const isolated = { ...process.env };
    for (const k of Object.keys(isolated))
      if (k.toUpperCase() === "PATH") delete isolated[k];
    isolated.PATH = [
      join(binary("codex"), ".."),
      join(process.env.SystemRoot, "System32"),
    ].join(";");
    let app = await start(t, dir, false, 0, isolated);
    assert.equal((await app.api("health")).git, false);
    await app.api(
      "providers/chat",
      {
        version: 0,
        base,
        protocol: "responses",
        name: "local",
        model: "gpt-6.3-astra",
        options: { auth: "none" },
      },
      200,
      "PUT",
    );
    const data = {
      version: 0,
      agent: "codex",
      provider: "chat",
      providerVersion: 1,
      goal: "你好",
    };
    await app.api("chats", { ...data, base: "HEAD" }, 400);
    await app.api("chats", { ...data, provider: undefined }, 400);
    const creation = { ...data, commandId: randomUUID() };
    const { task } = await app.api("chats", creation);
    assert.equal(task.mode, "chat");
    assert.equal(task.worktree, "");
    const path = "tasks/" + task.id;
    for (const action of ["diff", "terminal", "report", "export"])
      assert.equal(
        (await app.api(path + "/" + action, undefined, 400)).code,
        "PROJECT_REQUIRED",
      );
    for (const [action, extra] of [
      ["runs", { options: { permissionMode: "workspace-write" } }],
      ["settings", { autoRepair: 1 }],
      ["checks", {}],
      ["review", {}],
    ]) {
      assert.equal(
        (
          await app.api(
            path + "/" + action,
            { version: task.version, ...extra },
            400,
          )
        ).code,
        "PROJECT_REQUIRED",
      );
    }
    async function send(previous, message) {
      await app.api(path + "/runs", {
        version: previous.version,
        message,
        options: { permissionMode: "read-only", reasoningEffort: "low" },
      });
      return app.until(task.id, "answered", "failed");
    }
    const first = await send(task);
    assert.equal(first.status, "answered", JSON.stringify(first.log));
    assert.equal(first.reports.length, 0);
    assert.deepEqual(requests[0].input, [{ role: "user", content: data.goal }]);
    assert.deepEqual(requests[0].tools, []);
    assert.equal(requests[0].tool_choice, "none");
    assert.equal(requests[0].reasoning.effort, "low");
    assert.ok(!JSON.stringify(requests).includes(dir));
    assert.deepEqual((await app.api("projects")).projects, []);
    await app.stop();
    app = await start(t, dir, false, 0, isolated);
    const second = await send(first, "再说一次");
    assert.equal(second.status, "answered", JSON.stringify(second.log));
    assert.deepEqual(requests[1].input, [
      ...requests[0].input,
      { role: "assistant", content: "local-ok" },
      { role: "user", content: "再说一次" },
    ]);
    assert.equal((await app.api("usage?taskId=" + task.id)).rows.length, 2);
    const third = await send(second, "blocked");
    assert.equal(third.status, "failed");
    assert.equal(third.runs.at(-1).error, "CHAT_TOOL_BLOCKED");
    const deletion = {
      version: third.version,
      confirmed: true,
      commandId: randomUUID(),
    };
    await app.api(path + "/delete", { version: third.version }, 400);
    await app.api(path + "/delete", { ...deletion, version: 0 }, 409);
    const before = (await app.api("tasks")).lastEventSeq;
    const result = await app.api(path + "/delete", deletion);
    assert.deepEqual(result, { deleted: task.id });
    assert.deepEqual(await app.api(path + "/delete", deletion), result);
    assert.deepEqual(await app.api("chats", creation), result);
    assert.deepEqual((await app.api("tasks")).tasks, []);
    assert.deepEqual((await app.api("inbox")).items, []);
    await app.api(path, undefined, 404);
    assert.ok((await app.api("tasks")).lastEventSeq > before);
    assert.equal((await app.api("usage?taskId=" + task.id)).rows.length, 2);
    assert.equal(requests.length, 3);
    assert.deepEqual(
      readdirSync(dir).filter(
        (n) => n === "worktrees" || n.startsWith("chat-"),
      ),
      [],
    );
  },
);

test(
  "T08 tasks pin the requested model for streamed output, resume, usage and failures",
  { timeout: 60000 },
  async (t) => {
    if (!binary("codex")) return t.skip("Codex not installed");
    const dir = temp(t);
    const home = join(dir, "test-codex");
    mkdirSync(home);
    writeFileSync(
      join(home, "config.toml"),
      "check_for_update_on_startup=false\n[features]\nplugins=false\n",
    );
    const preload = new URL("./fixtures/isolated-codex.mjs", import.meta.url);
    const { api, until } = await start(t, dir, false, 0, {
      ...process.env,
      NODE_OPTIONS: "--import=" + preload.href,
    });
    const seen = [],
      optionsSeen = [];
    const marker = randomUUID();
    const base = await local(t, async (req, res) => {
      let body = "";
      for await (const c of req) body += c;
      const payload = JSON.parse(body);
      seen.push(payload.model);
      optionsSeen.push([payload.reasoning?.effort, payload.service_tier]);
      if (payload.model === "unavailable")
        return res.writeHead(403).end(marker);
      streamResponse(res);
    });
    const project = await register(api, dir, "chat");
    await api(
      "providers/sample",
      {
        name: "test",
        base,
        model: "default-model",
        protocol: "responses",
        options: { auth: "none" },
        version: 0,
      },
      200,
      "PUT",
    );
    const create = async (model) =>
      (
        await api("projects/" + project.id + "/tasks", {
          version: project.version,
          goal: "Return local-ok",
          checkIds: ["git-status"],
          confirmed: true,
          agent: "codex",
          provider: "sample",
          model,
        })
      ).task;
    const send = async (task, message, options) => {
      await api("tasks/" + task.id + "/runs", {
        version: task.version,
        message,
        options,
      });
      return until(task.id, "needs_review", "failed", "check_failed");
    };
    const draft = await create("gpt-6.3-astra");
    await api(
      "tasks/" + draft.id + "/delete",
      { version: draft.version, confirmed: true },
      400,
    );
    for (const options of [
      { permissionMode: "full-access" },
      { collaborationMode: "plan" },
      { fastMode: 1 },
      { permissionMode: "all" },
      { reasoningEffort: "bad" },
      { collaborationMode: "bad" },
      { unknown: true },
    ])
      await api(
        "tasks/" + draft.id + "/runs",
        { version: draft.version, options },
        400,
      );
    const plan = {
      permissionMode: "read-only",
      collaborationMode: "plan",
      reasoningEffort: "high",
      fastMode: true,
    };
    const first = await send(draft, undefined, plan);
    assert.equal(first.status, "needs_review", JSON.stringify(first.log));
    assert.equal(first.reports.at(-1).checks.length, 0);
    const inspection = first.reports.at(-1);
    assert.equal(inspection.result, "skipped");
    assert.equal(inspection.omitted[0].reason, "read-only");
    assert.match(
      (await api("tasks/" + first.id + "/export")).markdown,
      /未执行 · 只读模式/,
    );
    await api(
      "tasks/" + first.id + "/review",
      {
        version: first.version,
        reportId: inspection.id,
        snapshotId: inspection.snapshotId,
        decision: "accepted",
        reason: "missing waiver",
      },
      400,
    );
    // Editing the channel must not move a resumed thread to the new URL.
    const changed = await local(t, async (req, res) => {
      seen.push("changed");
      res.writeHead(403).end(marker);
    });
    await api(
      "providers/sample",
      {
        name: "edited",
        base: changed,
        model: "replacement",
        protocol: "responses",
        options: { auth: "none" },
        version: 1,
      },
      200,
      "PUT",
    );
    const normal = {
      permissionMode: "workspace-write",
      collaborationMode: "default",
      reasoningEffort: "medium",
      fastMode: false,
    };
    const second = await send(first, "Repeat your answer", normal);
    assert.equal(second.status, "needs_review", JSON.stringify(second.log));
    assert.deepEqual(
      second.runs.map((r) => r.options),
      [plan, normal],
    );
    assert.deepEqual(optionsSeen, [
      ["high", "priority"],
      ["medium", undefined],
    ]);
    const { runUsage } = await api("tasks?conversation=" + second.id);
    for (const run of second.runs)
      assert.deepEqual(runUsage[run.id], {
        units: { input: 2, output: 1, read: 0, write: 0 },
        micros: null,
        estimated: true,
      });
    assert.equal(second.reports.at(-1).checks.length, 1);
    assert.ok(second.runs[0].session);
    assert.equal(second.runs[1].session, second.runs[0].session);
    const { items } = await api("tasks/" + second.id + "/conversation");
    for (const run of second.runs) {
      assert.equal(
        items
          .filter((e) => e.runId === run.id && e.type === "run.output")
          .map((e) => e.text)
          .join(""),
        "local-ok",
      );
    }
    const { rows } = await api("usage");
    assert.deepEqual(
      rows.map((r) => r.units),
      Array(2).fill({ input: 2, output: 1, read: 0, write: 0 }),
    );
    assert.deepEqual(
      rows.map((r) => r.model),
      ["gpt-6.3-astra", "gpt-6.3-astra"],
    );
    assert.ok(
      rows.every((r) => r.provider === "sample" && r.estimate === null),
    );
    assert.deepEqual(
      rows.map((r) => r.runId),
      second.runs.map((r) => r.id),
    );
    // The test endpoint reused resp_local on two runs with identical usage.
    assert.equal(rows[0].requestHash, rows[1].requestHash);
    const duplicate = await api(
      "usage/reconcile",
      {
        confirmed: true,
        taskId: second.id,
        version: second.version,
        runId: rows[0].runId,
        responseId: "resp_local",
        billLineId: "example",
        provider: "sample",
        providerVersion: 1,
        inputTokens: 2,
        outputTokens: 1,
        currency: "USD",
        micros: 1,
      },
      400,
    );
    assert.equal(duplicate.code, "UNKNOWN_BILL");
    const continueWith = async (task, route) => {
      await api("tasks/" + task.id + "/runs", {
        version: task.version,
        message: "Confirm local-ok",
        route,
      });
      const result = await until(task.id, "needs_review", "failed");
      assert.equal(result.status, "needs_review");
      assert.equal(result.worktree, task.worktree);
      return result;
    };
    const alternate = {
      provider: "sample",
      providerVersion: 1,
      model: "local-alternate",
    };
    const third = await continueWith(second, alternate);
    assert.equal(third.runs.at(-1).session, second.runs[0].session);
    assert.deepEqual(
      third.runs.map((r) => r.route.model),
      ["gpt-6.3-astra", "gpt-6.3-astra", "local-alternate"],
    );
    assert.equal(seen.at(-1), alternate.model);
    await api(
      "providers/other",
      {
        name: "alternate",
        base,
        model: "new-default",
        protocol: "responses",
        options: { auth: "none" },
        version: 0,
      },
      200,
      "PUT",
    );
    const next = { ...alternate, provider: "other" };
    for (const [route, status, code] of [
      [next, 400, "CONFIRM_CHANNEL"],
      [{ ...next, providerVersion: 42 }, 409, "STALE_VERSION"],
      [{ ...next, model: "" }, 400, "INVALID_MODEL"],
    ]) {
      const failure = await api(
        "tasks/" + third.id + "/runs",
        { version: third.version, message: "must fail", route },
        status,
      );
      assert.equal(failure.code, code);
    }
    const { task: priced } = await api(
      "tasks/" + third.id + "/budget",
      {
        version: third.version,
        price: { rates: { input: 1, output: 2, read: 1, write: 1 } },
      },
      200,
      "PUT",
    );
    const pending = { ...next, confirmChannel: true };
    const denied = await api(
      "tasks/" + priced.id + "/runs",
      { version: priced.version, route: pending },
      400,
    );
    assert.equal(denied.code, "CONFIRM_PRICE");
    const fourth = await continueWith(priced, {
      ...pending,
      confirmPrice: true,
    });
    assert.equal(fourth.runs.at(-1).price.id, priced.price.id);
    assert.equal(fourth.runs[0].price, undefined);
    assert.notEqual(fourth.runs.at(-1).session, third.runs.at(-1).session);
    assert.deepEqual(fourth.runs.at(-1).route, next);
    assert.deepEqual(
      (await api("usage")).rows.map((r) => [r.provider, r.model]),
      [
        ["sample", "gpt-6.3-astra"],
        ["sample", "gpt-6.3-astra"],
        ["sample", alternate.model],
        ["other", next.model],
      ],
    );
    const error = await send(await create("unavailable"));
    assert.equal(error.status, "failed");
    assert.equal(error.runs[0].error, "FORBIDDEN");
    assert.ok(!JSON.stringify(error).includes(marker));
    assert.deepEqual(seen, [
      "gpt-6.3-astra",
      "gpt-6.3-astra",
      alternate.model,
      next.model,
      "changed",
    ]);
  },
);
