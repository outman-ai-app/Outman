import { test } from "node:test";
import assert from "node:assert/strict";
import { randomUUID } from "node:crypto";
import { createServer } from "node:http";
import { once } from "node:events";
import { createInterface } from "node:readline";
import {
  inspectProvider,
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
  const next = await start(t, dir, false);
  assert.deepEqual((await next.api("providers")).providers, [provider]);
  await next.stop();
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
