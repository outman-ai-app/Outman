import { createServer } from "node:http";
import {
  inspectProvider,
  testResponse,
} from "./packages/adapters/src/provider.ts";
import { once } from "node:events";
import { createInterface } from "node:readline";
import { isAbsolute } from "node:path";
import { fileURLToPath } from "node:url";
const lines = createInterface({ input: process.stdin, crlfDelay: Infinity });
const [line] = await once(lines, "line");
const {
  token,
  dir,
  demo = false,
  protocol,
  port = 0,
  instance,
} = JSON.parse(line);
if (
  !/^[a-f0-9]{64}$/.test(token) ||
  !isAbsolute(dir) ||
  protocol !== 1 ||
  !instance
)
  process.exit(2);
async function checkChat(profile, key) {
  try {
    return await testResponse(profile, key);
  } catch {
    return { code: "INVALID_OPTIONS" };
  }
}
const host = "127.0.0.1";
// Bind before importing Nitro. The OS chooses the ephemeral port without a probe/rebind race.
let listener;
const server = createServer((req, res) =>
  listener ? listener(req, res) : res.writeHead(503).end(),
);
for (let i = 0; i < 3; i++) {
  try {
    server.listen(i ? 0 : port, host);
    await once(server, "listening");
    break;
  } catch (e) {
    if (e.code !== "EADDRINUSE" || i === 2) throw e;
  }
}
const bound = server.address().port;
Object.assign(process.env, { NITRO_HOST: host, NITRO_PORT: String(bound) });
globalThis.workspaceHost = {
  token,
  dir,
  demo: demo === true,
  worker: fileURLToPath(
    new URL("./packages/storage/src/worker.ts", import.meta.url),
  ),
  port: bound,
};
const { listener: handle } = await import("./server/index.mjs");
await globalThis.workspaceHost.ready;
listener = handle;
process.stdout.write(
  JSON.stringify({ protocol: 1, instance, port: bound, ready: true }) + "\n",
);
lines.on("line", async (line) => {
  try {
    const { id, key, inspect, testChat } = JSON.parse(line);
    if (
      testChat &&
      !demo &&
      typeof id === "string" &&
      typeof key === "string"
    ) {
      const inspection = await checkChat(testChat, key);
      process.stdout.write(JSON.stringify({ id, inspection }) + "\n");
      return;
    }
    if (inspect && !demo && typeof id === "string" && typeof key === "string") {
      let result;
      try {
        result = await inspectProvider(inspect, key, inspect.kind);
      } catch (e) {
        result = {
          modelError: [
            "KEY_REQUIRED",
            "INVALID_HEADER",
            "INVALID_ENDPOINT",
            "CROSS_ORIGIN",
            "QUOTA_URL",
          ].includes(e.message)
            ? e.message
            : "INVALID_OPTIONS",
          models: [],
        };
      }
      process.stdout.write(JSON.stringify({ id, inspection: result }) + "\n");
      return;
    }
    if (typeof key === "string" && typeof id === "string")
      globalThis.workspaceHost.credential(id, key);
  } catch {}
});
let stopping = false;
async function stop() {
  if (stopping) return;
  stopping = true;
  // Let pending Windows socket close callbacks drain before Node exits.
  process.stdin.pause();
  const closed = once(server, "close");
  server.close();
  server.closeAllConnections();
  await Promise.all([closed, globalThis.workspaceHost.close()]);
  process.exitCode = 0;
}
lines.on("close", stop);
process.on("SIGTERM", stop);
if (lines.closed) await stop();
