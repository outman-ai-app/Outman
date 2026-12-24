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
  testResponse,
  runGateway,
  settings,
  resolveRoute,
} from "../packages/adapters/src/provider.ts";
import { start, temp } from "./fixtures/service.mjs";
import { readFileSync, readdirSync } from "node:fs";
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
test("T08 one confirmed chat test uses one POST, no redirects, fixed input, sanitized results", async (t) => {
  const secret = randomUUID(),
    calls = [];
  const base = await local(t, async (req, res) => {
    let data = "";
    for await (const part of req) data += part;
    calls.push([
      req.method,
      req.url,
      req.headers.authorization === "Bearer " + secret,
      JSON.parse(data),
    ]);
    if (req.url.startsWith("/redirect"))
      return res.writeHead(307, { location: base + "/v1/responses" }).end();
    if (req.url.startsWith("/deny")) return res.writeHead(403).end(secret);
    if (req.url.startsWith("/wrong"))
      return res.end(JSON.stringify({ output_text: secret }));
    if (req.url.startsWith("/json"))
      return res.end(JSON.stringify({ output_text: "OK" }));
    res.writeHead(200, { "content-type": "text/event-stream; charset=utf-8" });
    res.write(
      'data: {"type":"response.output_text.delta","delta":"O"}\r\n\r\n',
    );
    if (req.url.startsWith("/partial")) return res.end();
    res.end(
      'data: {"type":"response.output_text.delta","delta":"K"}\n\ndata: {"type":"response.completed","response":{"status":"completed"}}\n\n',
    );
  });
  const p = {
    base: base + "/v1",
    model: "sample-model",
    protocol: "responses",
    options: { auth: "auto" },
  };
  for (const [path, code] of [
    ["redirect", "PROVIDER_ERROR"],
    ["deny", "FORBIDDEN"],
    ["wrong", "UNEXPECTED_REPLY"],
    ["partial", "INCOMPLETE"],
    ["json", "OK"],
  ]) {
    const before = calls.length;
    assert.deepEqual(
      await testResponse({ ...p, base: base + "/" + path }, secret),
      { code },
    );
    assert.equal(calls.length, before + 1);
  }
  const dir = temp(t),
    app = await start(t, dir, false);
  const { provider } = await app.api(
    "providers/sample",
    { ...p, name: "local", version: 0 },
    200,
    "PUT",
  );
  async function check(child, lines) {
    const id = randomUUID(),
      response = once(lines, "line", { signal: AbortSignal.timeout(6000) });
    child.stdin.write(
      JSON.stringify({ id, key: secret, testChat: provider }) + "\n",
    );
    assert.deepEqual(JSON.parse((await response)[0]), {
      id,
      inspection: { code: "OK" },
    });
  }
  await check(app.child, createInterface({ input: app.child.stdout }));
  await app.stop();
  assert.equal(app.child.exitCode, 0);
  assert.equal(calls.length, 6);
  for (const [method, path, auth, body] of calls) {
    assert.equal(method, "POST");
    assert.ok(path.endsWith("/v1/responses") && auth);
    assert.deepEqual(body, {
      model: p.model,
      store: false,
      stream: true,
      instructions: "Reply with exactly OK.",
      input: [
        {
          role: "user",
          content: [{ type: "input_text", text: "Reply with exactly OK." }],
        },
      ],
    });
  }
});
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
  "T08 real Codex reaches local Responses after a denied model list",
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
      res.writeHead(200, { "content-type": "text/event-stream" });
      const item = {
        id: "msg_local",
        type: "message",
        role: "assistant",
        content: [{ type: "output_text", text: "local-ok", annotations: [] }],
      };
      for (const event of [
        {
          type: "response.created",
          response: { id: "resp_local", status: "in_progress", output: [] },
        },
        {
          type: "response.output_item.added",
          output_index: 0,
          item: { ...item, content: [] },
        },
        {
          type: "response.output_text.delta",
          item_id: item.id,
          output_index: 0,
          content_index: 0,
          delta: "local-ok",
        },
        { type: "response.output_item.done", output_index: 0, item },
        {
          type: "response.completed",
          response: {
            id: "resp_local",
            status: "completed",
            output: [item],
            usage: { input_tokens: 2, output_tokens: 1, total_tokens: 3 },
          },
        },
      ])
        res.write(
          "event: " + event.type + "\ndata: " + JSON.stringify(event) + "\n\n",
        );
      res.end();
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
    const signal = AbortSignal.timeout(18000);
    const gateway = await runGateway(profile, key, signal);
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
    let text = "";
    try {
      await codex(
        {
          cwd,
          gateway,
          model: "sample-model",
          message: "Return local-ok",
          signal,
        },
        {
          text: (s) => (text += s),
          session() {},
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
      assert.equal(text, "local-ok");
      assert.deepEqual(calls, [
        ["GET", "/v1/models", true],
        ["POST", "/v1/responses", true],
      ]);
    } finally {
      if (allowed === undefined) delete env.GIT_ALLOW_PROTOCOL;
      else env.GIT_ALLOW_PROTOCOL = allowed;
      if (old === undefined) delete env.CODEX_HOME;
      else env.CODEX_HOME = old;
      gateway.close();
    }
  },
);
