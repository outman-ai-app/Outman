// Both tasks use the installed CLI. Model discovery and inference stay on loopback.
import { createServer } from "node:http";
import { once } from "node:events";
import { join } from "node:path";
import { tmpdir } from "node:os";
import { mkdirSync, writeFileSync } from "node:fs";
import { createInterface } from "node:readline";
import assert from "node:assert/strict";
import { register } from "./projects.mjs";
import { start } from "./service.mjs";
import { streamResponse } from "./responses.mjs";

const id = process.argv[2];
assert.match(id, /^[a-f0-9]{32}$/);
const dir = join(tmpdir(), "AW-UI-" + id);
mkdirSync(dir);
const mark = (name) => writeFileSync(join(dir, name), "ok");
const pending = new Map();
const servers = [];
let discovery;
const app = await start({ after() {} }, dir, false);
try {
  const project = await register(app.api, dir, "运费示例");
  for (const [name, title, label] of [
    ["primary", "运费实现", "开发渠道"],
    ["secondary", "使用说明", "文档渠道"],
  ]) {
    const server = createServer(async (req, res) => {
      if (req.method === "GET" && req.url === "/v1/models") {
        discovery = res;
        mark("querying");
        return;
      }
      if (req.method !== "POST" || req.url !== "/v1/responses")
        return res.writeHead(404).end();
      let raw = "";
      for await (const chunk of req) raw += chunk;
      const body = JSON.parse(raw);
      const message = name === "primary" ? "仅核对计费规则" : "仅核对文档示例";
      const other = name === "primary" ? "仅核对文档示例" : "仅核对计费规则";
      if (
        pending.has(name) ||
        body.model !== name + "-next" ||
        !raw.includes(message) ||
        raw.includes(other)
      ) {
        mark("mixed");
        return res.writeHead(400).end();
      }
      pending.set(name, res);
      mark("sent-" + name);
      // Neither run can complete until both independent requests have arrived.
      if (pending.size === 2) {
        for (const response of pending.values()) streamResponse(response);
        mark("both");
      }
    });
    server.listen(0, "127.0.0.1");
    await once(server, "listening");
    servers.push(server);
    await app.api(
      "providers/" + name,
      {
        version: 0,
        name: label,
        model: name + "-default",
        models: [name + "-next", "gpt-6.3-astra"],
        base: "http://127.0.0.1:" + server.address().port + "/v1",
        protocol: "responses",
        options: { auth: "none" },
      },
      200,
      "PUT",
    );
    await app.api("projects/" + project.id + "/tasks", {
      version: project.version,
      goal: title,
      agent: "codex",
      provider: name,
    });
  }
} finally {
  await app.stop();
}
mark("ready");
const pipe = createInterface({ input: process.stdin });
pipe.on("line", (line) => {
  if (line === "release" && discovery) {
    discovery.writeHead(200, { "content-type": "application/json" });
    discovery.end(
      JSON.stringify({
        data: [
          { id: "refreshed-model" },
          { id: "primary-next" },
          { id: "secondary-next" },
        ],
      }),
    );
  }
});
pipe.on("close", () => {
  for (const server of servers) {
    server.close();
    server.closeAllConnections();
  }
});
