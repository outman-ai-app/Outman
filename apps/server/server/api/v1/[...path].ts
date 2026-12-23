import { defineEventHandler, setResponseStatus } from "h3";
import { once } from "node:events";
import { setTimeout as delay } from "node:timers/promises";
import { host, fail } from "../../services/host";
export default defineEventHandler(async (e) => {
  const url = new URL(e.path, "http://127.0.0.1"),
    path = url.pathname.slice(8);
  if (path === "events" && e.method === "GET") {
    let after = Number(url.searchParams.get("after") || 0);
    if (!Number.isSafeInteger(after) || after < 0)
      return fail(e, 400, "BAD_CURSOR");
    const res = e.node.res;
    res.writeHead(200, {
      "Content-Type": "text/event-stream; charset=utf-8",
      "Cache-Control": "no-store",
    });
    res.write(": ready\n\n");
    let heartbeat = Date.now();
    while (!res.destroyed) {
      const { body } = await host.request("events", "GET", { after });
      const batch = body.events as { seq: number }[];
      if (!batch) break;
      for (const item of batch) {
        after = item.seq;
        if (
          !res.write(
            "id: " + after + "\ndata: " + JSON.stringify(item) + "\n\n",
          )
        ) {
          try {
            await once(res, "drain", { signal: AbortSignal.timeout(5000) });
          } catch {
            return res.end();
          }
        }
      }
      if (Date.now() - heartbeat > 10000) {
        res.write(": heartbeat\n\n");
        heartbeat = Date.now();
      }
      if (batch.length < 64) await delay(160);
    }
    res.end();
    return;
  }
  let body: unknown = Object.fromEntries(url.searchParams);
  if (e.method !== "GET") {
    const req = e.node.req;
    if (!req.headers["content-type"]?.startsWith("application/json"))
      return fail(e, 415, "JSON_REQUIRED");
    const chunks: Buffer[] = [];
    let size = 0;
    try {
      for await (const c of req) {
        size += c.length;
        if (size > 131072) return fail(e, 413, "TOO_LARGE");
        chunks.push(c);
      }
      body = JSON.parse(Buffer.concat(chunks).toString());
    } catch {
      return fail(e, 400, "INVALID_JSON");
    }
    if (!body || typeof body !== "object" || Array.isArray(body))
      return fail(e, 400, "INVALID_BODY");
  }
  const result = await host.request(path, e.method, body);
  setResponseStatus(e, result.status);
  return result.body;
});
