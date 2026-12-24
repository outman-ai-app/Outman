import { endpoint } from "./claude.ts";
import { createServer } from "node:http";
import { randomUUID } from "node:crypto";
import { once } from "node:events";
import { Readable } from "node:stream";
import { pipeline } from "node:stream/promises";

type Fields = Record<string, unknown>;
function demand(ok: unknown, code = "INVALID_OPTIONS"): asserts ok {
  if (!ok) throw Error(code);
}
const options = {
  auth: ["auto", "bearer", "apikey", "google", "none"],
  balance: ["off", "auto", "sub2api", "newapi"],
  currency: ["auto", "USD", "CNY", "EUR"],
  quota: ["off", "v1"],
};
const addresses = [
  "anthropic",
  "chat",
  "responses",
  "gemini",
  "balanceUrl",
  "quotaUrl",
];
export function settings(base: string, raw: unknown) {
  demand(raw && typeof raw === "object" && !Array.isArray(raw));
  const data = raw as Fields;
  const out: Record<string, string> = {};
  for (const k of Object.keys(data))
    demand(
      Object.hasOwn(options, k) || addresses.includes(k) || k === "headerNames",
    );
  for (const [k, values] of Object.entries(options)) {
    const v = data[k] ?? values[0];
    demand(typeof v === "string" && values.includes(v));
    out[k] = v;
  }
  for (const k of addresses) {
    const v = data[k] ?? "";
    demand(typeof v === "string" && v.length <= 500);
    out[k] = v ? endpoint(v) : "";
    demand(
      !v || new URL(out[k]).origin === new URL(base).origin,
      "CROSS_ORIGIN",
    );
  }
  demand(out.quota === "off" || out.quotaUrl, "QUOTA_URL");
  const names = data.headerNames ?? "";
  demand(typeof names === "string");
  const list = names ? names.split(",") : [];
  demand(
    list.length <= 8 &&
      new Set(list.map((n) => n.toLowerCase())).size === list.length,
    "INVALID_HEADER",
  );
  for (const n of list) {
    demand(
      /^[a-zA-Z][a-zA-Z0-9-]{0,62}$/.test(n) &&
        !/^(?:host|connection|cookie|set-cookie|authorization|content-length|transfer-encoding|te|upgrade|expect|trailer|forwarded|origin|referer|x-api-key|x-goog-api-key|anthropic-version|accept|content-type|accept-encoding|via|keep-alive|user-agent)$|^(?:proxy-|sec-|x-forwarded-|x-real-|x-original-|x-rewrite-)/i.test(
          n,
        ),
      "INVALID_HEADER",
    );
  }
  out.headerNames = names;
  return out;
}
export type Profile = {
  base: string;
  protocol: string;
  options?: Record<string, string>;
};
export function resolveRoute(p: Profile, kind = p.protocol) {
  const base = endpoint(p.base),
    config = settings(base, p.options ?? {});
  demand(["anthropic", "responses", "chat", "gemini"].includes(kind));
  const root = base.replace(/\/v1(?:beta)?$/, "");
  const url =
    config[kind] ||
    (!p.options && kind === "anthropic" ? base : "") ||
    (kind === "anthropic"
      ? root
      : root + (kind === "gemini" ? "/v1beta" : "/v1"));
  const auth =
    config.auth === "auto"
      ? kind === "anthropic"
        ? "apikey"
        : kind === "gemini"
          ? "google"
          : "bearer"
      : config.auth;
  return { url, auth, config, root };
}
export function credentials(p: Profile, secret: string, kind = p.protocol) {
  const { config, auth } = resolveRoute(p, kind);
  const names = config.headerNames ? config.headerNames.split(",") : [];
  const values: string[] = names.length ? JSON.parse(secret) : [secret];
  demand(
    Array.isArray(values) &&
      values.length === names.length + 1 &&
      values.every((v) => typeof v === "string" && /^[\x20-\x7e]*$/.test(v)),
    "INVALID_HEADER",
  );
  const key = values[0].trim();
  demand(auth === "none" || key, "KEY_REQUIRED");
  const headers: Record<string, string> = {};
  names.forEach((n, i) => {
    demand(values[i + 1].trim(), "INVALID_HEADER");
    headers[n] = values[i + 1].trim();
  });
  if (auth === "apikey") headers["x-api-key"] = key;
  if (auth === "google") headers["x-goog-api-key"] = key;
  if (auth === "bearer") headers.authorization = "Bearer " + key;
  if (kind === "anthropic") headers["anthropic-version"] = "2023-06-01";
  return headers;
}

function status(n: number) {
  return n === 401
    ? "INVALID_KEY"
    : n === 403
      ? "FORBIDDEN"
      : n === 402
        ? "INSUFFICIENT_FUNDS"
        : n === 429
          ? "RATE_LIMIT"
          : n === 404
            ? "UNSUPPORTED"
            : "PROVIDER_ERROR";
}
async function read(
  url: string,
  headers: Record<string, string>,
  signal: AbortSignal,
) {
  const r = await fetch(url, { headers, redirect: "manual", signal });
  if (!r.ok || !r.body) {
    await r.body?.cancel();
    throw Error(status(r.status));
  }
  const parts: Uint8Array[] = [];
  let size = 0;
  for await (const chunk of r.body as unknown as AsyncIterable<Uint8Array>) {
    size += chunk.length;
    demand(size <= 1024 * 1024, "INVALID_REPLY");
    parts.push(chunk);
  }
  const data = JSON.parse(Buffer.concat(parts).toString());
  demand(data && typeof data === "object", "INVALID_REPLY");
  if (data.success === false || data.error) throw Error("PROVIDER_ERROR");
  return data;
}
function number(x: unknown) {
  if (typeof x === "string" && /^-?\d+(\.\d+)?$/.test(x)) x = Number(x);
  return typeof x === "number" && Number.isFinite(x) ? x : undefined;
}
export async function inspectProvider(
  p: Profile,
  secret: string,
  kind: string,
) {
  const { url, config: c, root } = resolveRoute(p, kind);
  const headers = credentials(p, secret, kind);
  const signal = AbortSignal.timeout(9000);
  const get = (path: string) => read(path, headers, signal);
  const models = async () => {
    const r = await get(
      url + (kind === "anthropic" ? "/v1/models" : "/models"),
    );
    const list: unknown[] = r.models ?? r.data;
    demand(Array.isArray(list), "INVALID_REPLY");
    const ids = list
      .map((v) => {
        const row = v as Fields | null;
        return String(row?.id ?? row?.name ?? "").replace(/^models\//, "");
      })
      .filter(
        (id) =>
          /^[\w./:@+-]{1,100}$/.test(id) &&
          !Object.values(headers).some((v) =>
            id.includes(v.replace(/^Bearer /, "")),
          ),
      );
    return [...new Set(ids)].slice(0, 500);
  };
  const balance = async () => {
    if (c.balance === "off") return "";
    const paths = c.balanceUrl
      ? [c.balanceUrl]
      : c.balance === "auto"
        ? [root + "/v1/usage", root + "/api/user/self"]
        : [root + (c.balance === "sub2api" ? "/v1/usage" : "/api/user/self")];
    for (const path of paths) {
      try {
        const r = await get(path),
          d = r.data ?? r;
        const value = number(
          d.balance ??
            d.remaining_balance ??
            d.remaining ??
            d.available_balance,
        );
        const unit =
          c.currency !== "auto"
            ? c.currency
            : typeof d.currency === "string" && /^[A-Z]{3}$/.test(d.currency)
              ? d.currency
              : "";
        if (value !== undefined) return (value + " " + unit).trim();
        if (number(d.quota) !== undefined)
          return String(number(d.quota)) + " units";
      } catch (e) {
        if (
          !(e instanceof Error) ||
          e.message !== "UNSUPPORTED" ||
          path === paths.at(-1)
        )
          throw e;
      }
    }
    throw Error("INVALID_REPLY");
  };
  const quota = async () => {
    if (c.quota === "off") return "";
    const r = await get(c.quotaUrl),
      d = r.data ?? r;
    const rows = [
      d.account ?? d,
      ...(Array.isArray(d.windows) ? d.windows : []),
    ].slice(0, 9);
    const result = rows
      .map((w) => {
        const limit = number(w?.limit ?? w?.total),
          used = number(w?.used);
        const left =
          number(w?.remaining) ??
          (limit !== undefined && used !== undefined
            ? limit - used
            : undefined);
        const name =
          typeof w?.name === "string" && /^[\p{L}\d _.-]{1,20}$/u.test(w.name)
            ? w.name + " "
            : "";
        return left === undefined
          ? ""
          : name + left + (limit !== undefined ? " / " + limit : "");
      })
      .filter(Boolean);
    demand(result.length, "INVALID_REPLY");
    return result.join(" · ");
  };
  const [m, b, q] = await Promise.allSettled([models(), balance(), quota()]);
  const error = (e: unknown) =>
    signal.aborted
      ? "TIMEOUT"
      : e instanceof Error &&
          [
            "INVALID_KEY",
            "FORBIDDEN",
            "INSUFFICIENT_FUNDS",
            "RATE_LIMIT",
            "UNSUPPORTED",
            "PROVIDER_ERROR",
            "INVALID_REPLY",
          ].includes(e.message)
        ? e.message
        : e instanceof SyntaxError
          ? "INVALID_REPLY"
          : "NETWORK";
  return {
    models: m.status === "fulfilled" ? m.value : [],
    modelError: m.status === "rejected" ? error(m.reason) : "",
    balance: b.status === "fulfilled" ? b.value : "",
    balanceError: b.status === "rejected" ? error(b.reason) : "",
    quota: q.status === "fulfilled" ? q.value : "",
    quotaError: q.status === "rejected" ? error(q.reason) : "",
  };
}

// A single user-confirmed generation, independent of discovery and task runs.
// Never return upstream text, raw errors or headers to the private control pipe.
export async function testResponse(
  p: Profile & { model: string },
  secret: string,
) {
  const { url } = resolveRoute(p);
  demand(p.protocol === "responses" && /^[\w./:@+-]{1,100}$/.test(p.model));
  const headers = credentials(p, secret);
  const signal = AbortSignal.timeout(45000);
  const reply = (code: string) => ({ code });
  let sent = false;
  try {
    const r = await fetch(url + "/responses", {
      method: "POST",
      redirect: "manual",
      signal,
      headers: { ...headers, "content-type": "application/json" },
      body: JSON.stringify({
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
      }),
    });
    sent = true;
    if (!r.ok || !r.body) {
      await r.body?.cancel();
      return reply(status(r.status));
    }
    const decoder = new TextDecoder();
    const stream = r.headers.get("content-type")?.includes("text/event-stream");
    let size = 0,
      buf = "",
      delta = "",
      done = "";
    function complete(data: any) {
      if (!data || data.error || (data.status && data.status !== "completed"))
        return reply("INCOMPLETE");
      const text =
        data.output
          ?.filter((v: any) => v.type === "message" && v.role === "assistant")
          .flatMap((v: any) => v.content)
          .filter((v: any) => v.type === "output_text")
          .map((v: any) => v.text)
          .join("") ||
        data.output_text ||
        done ||
        delta;
      return reply(text?.trim() === "OK" ? "OK" : "UNEXPECTED_REPLY");
    }
    function event(line: string) {
      if (!line.startsWith("data:")) return;
      const data = line.slice(5).trim();
      if (!data || data === "[DONE]") return;
      const v = JSON.parse(data);
      if (v.type === "response.output_text.delta") delta += v.delta;
      if (v.type === "response.output_text.done") done += v.text;
      if (v.type === "response.completed") return complete(v.response);
      if (["error", "response.failed", "response.incomplete"].includes(v.type))
        return reply("INCOMPLETE");
    }
    for await (const chunk of r.body as unknown as AsyncIterable<Uint8Array>) {
      size += chunk.length;
      if (size > 1024 * 1024) return reply("INVALID_REPLY");
      buf += decoder.decode(chunk, { stream: true });
      if (stream) {
        const lines = buf.split("\n");
        buf = lines.pop()!;
        for (const line of lines) {
          const result = event(line);
          if (result) return result;
        }
      }
    }
    buf += decoder.decode();
    return stream
      ? (event(buf) ?? reply("INCOMPLETE"))
      : complete(JSON.parse(buf));
  } catch {
    return reply(
      signal.aborted ? "TIMEOUT" : sent ? "INVALID_REPLY" : "NETWORK",
    );
  }
}

// Keep provider secrets out of CLI subprocesses. Each run has one authenticated
// loopback listener with a fixed upstream and a narrow set of request paths.
export async function runGateway(
  p: Profile,
  secret: string,
  signal: AbortSignal,
) {
  const { url } = resolveRoute(p),
    headers = credentials(p, secret);
  const token = randomUUID(),
    anthropic = p.protocol === "anthropic";
  const server = createServer(async (req, res) => {
    const path = req.url?.split("?")[0];
    const allowed = anthropic
      ? ["/v1/messages", "/v1/messages/count_tokens"]
      : ["/responses"];
    if (
      req.method !== "POST" ||
      !path ||
      !allowed.includes(path) ||
      (anthropic
        ? req.headers["x-api-key"] !== token
        : req.headers.authorization !== "Bearer " + token)
    ) {
      res.writeHead(403).end();
      return;
    }
    const controller = new AbortController();
    res.once("close", () => controller.abort());
    try {
      const beta = req.headers["anthropic-beta"];
      const response = await fetch(url + path, {
        method: "POST",
        redirect: "manual",
        body: Readable.toWeb(req) as unknown as BodyInit,
        duplex: "half",
        signal: AbortSignal.any([signal, controller.signal]),
        headers: {
          ...headers,
          "content-type": "application/json",
          ...(anthropic && typeof beta === "string"
            ? { "anthropic-beta": beta }
            : {}),
        },
      } as RequestInit);
      if (!response.ok || !response.body) {
        await response.body?.cancel();
        const message = status(response.status);
        res
          .writeHead(response.status >= 400 ? response.status : 502, {
            "content-type": "application/json",
          })
          .end(JSON.stringify({ error: { message } }));
        return;
      }
      res.writeHead(response.status, {
        "content-type":
          response.headers.get("content-type") ?? "application/json",
      });
      await pipeline(
        Readable.fromWeb(
          response.body as import("node:stream/web").ReadableStream<Uint8Array>,
        ),
        res,
      );
    } catch {
      if (!res.headersSent) res.writeHead(502);
      res.end();
    }
  });
  server.listen(0, "127.0.0.1");
  await once(server, "listening");
  const address = server.address();
  demand(address && typeof address !== "string");
  return {
    base: "http://127.0.0.1:" + address.port,
    key: token,
    close() {
      server.close();
      server.closeAllConnections();
    },
  };
}
