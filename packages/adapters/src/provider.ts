import { chatBody, chatStream, type ChatTurn } from "./chat.ts";
import { endpoint } from "./claude.ts";
import { createServer } from "node:http";
import { randomUUID } from "node:crypto";
import { once } from "node:events";
import { Readable, Transform } from "node:stream";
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

export function validModel(id: unknown): id is string {
  return (
    typeof id === "string" &&
    /^[\w./:@+-]{1,100}$/.test(id) &&
    !/^(?:sk-|-)/i.test(id)
  );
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
          validModel(id) &&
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

// Only explicit USD charges qualify as paid. A quota change, a rate or a
// currency-less cost field cannot be attributed to this request.
type Receipt = { input: number; output: number; micros: number };
type ResponseReceipt = Omit<Receipt, "micros"> & {
  micros?: number;
  responseId?: string;
};
export function validResponseId(id: unknown): id is string {
  return (
    typeof id === "string" && /^[a-zA-Z0-9][a-zA-Z0-9_.:-]{0,255}$/.test(id)
  );
}
export function billedUsage(raw: unknown): Receipt | undefined {
  const usage = raw as Fields | null;
  const amount = number(usage?.billed_cost_usd ?? usage?.actual_cost_usd);
  const input = usage?.input_tokens,
    output = usage?.output_tokens;
  if (
    amount === undefined ||
    amount < 0 ||
    typeof input !== "number" ||
    typeof output !== "number" ||
    !Number.isSafeInteger(input) ||
    !Number.isSafeInteger(output) ||
    input < 0 ||
    output < 0
  )
    return;
  const micros = Math.round(amount * 1e6);
  if (Number.isSafeInteger(micros)) return { input, output, micros };
}
// Keep the response ID only until the corresponding usage delta arrives.
function responseReceipt(response: Fields): ResponseReceipt | undefined {
  const usage = response?.usage as Fields;
  const bill = billedUsage(usage);
  if (!validResponseId(response?.id)) return bill;
  const input = usage?.input_tokens,
    output = usage?.output_tokens;
  if (
    typeof input !== "number" ||
    !Number.isSafeInteger(input) ||
    input < 0 ||
    typeof output !== "number" ||
    !Number.isSafeInteger(output) ||
    output < 0
  )
    return;
  return { input, output, responseId: response.id, micros: bill?.micros };
}
function observeResponse(
  report: (code: string) => void,
  complete: (receipt: ResponseReceipt | undefined) => void,
) {
  let pending = "";
  let overflow = false;
  function inspect(line: string) {
    if (
      !line.startsWith("data:") ||
      !/response\.(failed|incomplete|completed)|"error"/.test(line)
    )
      return;
    try {
      const event = JSON.parse(line.slice(5));
      if (event.type === "response.completed")
        return complete(responseReceipt(event.response));
      if (event.type === "response.incomplete") return report("INCOMPLETE");
      if (event.type !== "response.failed" && event.type !== "error") return;
      const error = event.response?.error ?? event.error ?? event;
      switch (error.code ?? error.type) {
        case "model_not_found":
          return report("MODEL_UNAVAILABLE");
        case "invalid_api_key":
          return report("INVALID_KEY");
        case "insufficient_quota":
          return report("INSUFFICIENT_FUNDS");
        case "rate_limit_exceeded":
        case "rate_limit_error":
          return report("RATE_LIMIT");
        case "context_length_exceeded":
          return report("CONTEXT_LIMIT");
        default:
          report("PROVIDER_ERROR");
      }
    } catch {
      /* Ignore non-JSON data and keep forwarding. */
    }
  }
  return new Transform({
    transform(chunk: Buffer, _, callback) {
      // Only ASCII type/code fields are inspected, so chunks may split UTF-8.
      const parts = chunk.toString("latin1").split("\n");
      for (let i = 0; i < parts.length; i++) {
        if (pending.length + parts[i].length > 16384) overflow = true;
        if (!overflow) pending += parts[i];
        if (i < parts.length - 1) {
          if (!overflow) inspect(pending);
          pending = "";
          overflow = false;
        }
      }
      callback(null, chunk);
    },
    flush(callback) {
      if (!overflow) inspect(pending);
      callback();
    },
  });
}

// Keep provider secrets out of CLI subprocesses. Each run has one authenticated
// loopback listener with a fixed upstream and a narrow set of request paths.
export async function runGateway(
  p: Profile,
  secret: string,
  signal: AbortSignal,
  chat?: ChatTurn,
) {
  let sent = false;
  const { url } = resolveRoute(p),
    headers = credentials(p, secret);
  const token = randomUUID(),
    anthropic = p.protocol === "anthropic";
  let failure = "";
  let receipt: ResponseReceipt | undefined;
  let inFlight = 0,
    ambiguous = false;
  function takeReceipt(input: number, output: number) {
    const current = receipt;
    receipt = undefined;
    if (
      !ambiguous &&
      current &&
      current.input === input &&
      current.output === output
    )
      return current;
  }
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
    const generation = !path.endsWith("/count_tokens");
    if (chat) {
      req.resume();
      if (!generation || sent) {
        res.writeHead(403).end();
        return;
      }
      sent = true;
    }
    let completed = false;
    if (generation) {
      // CLI usage has no request ID. Never guess when generations overlap
      // or a previous response has not yet been consumed in this run.
      if (inFlight++ || receipt) ambiguous = true;
      failure = "";
      receipt = undefined;
    }
    const controller = new AbortController();
    res.once("close", () => controller.abort());
    try {
      const beta = req.headers["anthropic-beta"];
      const response = await fetch(url + path, {
        method: "POST",
        redirect: "manual",
        body: chat
          ? chatBody(chat, anthropic)
          : (Readable.toWeb(req) as unknown as BodyInit),
        duplex: "half",
        signal: AbortSignal.any([signal, controller.signal]),
        headers: {
          ...headers,
          "content-type": "application/json",
          ...(!chat && anthropic && typeof beta === "string"
            ? { "anthropic-beta": beta }
            : {}),
        },
      } as RequestInit);
      if (!response.ok || !response.body) {
        await response.body?.cancel();
        const message = [400, 422].includes(response.status)
          ? "REQUEST_REJECTED"
          : status(response.status);
        if (generation) failure = message;
        res
          .writeHead(response.status >= 400 ? response.status : 502, {
            "content-type": "application/json",
          })
          .end(JSON.stringify({ error: { message } }));
        return;
      }
      if (
        chat &&
        !response.headers
          .get("content-type")
          ?.toLowerCase()
          .startsWith("text/event-stream")
      ) {
        await response.body.cancel();
        failure = "CHAT_PROTOCOL";
        res.writeHead(502).end();
        return;
      }
      res.writeHead(response.status, {
        "content-type":
          response.headers.get("content-type") ?? "application/json",
      });
      const upstream = Readable.fromWeb(
        response.body as import("node:stream/web").ReadableStream<Uint8Array>,
      );
      const stream = chat ? upstream.pipe(chatStream(anthropic)) : upstream;
      if (chat) {
        upstream.on("error", (error) => stream.destroy(error));
        stream.on("error", (error) => {
          if (["CHAT_TOOL_BLOCKED", "CHAT_PROTOCOL"].includes(error.message))
            failure = error.message;
          upstream.destroy();
        });
      }
      if (
        generation &&
        response.headers
          .get("content-type")
          ?.toLowerCase()
          .includes("text/event-stream")
      )
        await pipeline(
          stream,
          observeResponse(
            (code) => {
              failure = code;
            },
            (value) => {
              if (completed) ambiguous = true;
              completed = true;
              if (!anthropic && !ambiguous) receipt = value;
            },
          ),
          res,
        );
      else await pipeline(stream, res);
    } catch {
      if (
        generation &&
        !failure &&
        !signal.aborted &&
        !controller.signal.aborted
      )
        failure = "NETWORK";
      if (!res.headersSent) res.writeHead(502);
      res.end();
    } finally {
      if (generation) --inFlight;
    }
  });
  server.listen(0, "127.0.0.1");
  await once(server, "listening");
  const address = server.address();
  demand(address && typeof address !== "string");
  return {
    base: "http://127.0.0.1:" + address.port,
    key: token,
    takeReceipt,
    takeBill(input: number, output: number) {
      return takeReceipt(input, output)?.micros;
    },
    get failure() {
      return failure;
    },
    close() {
      server.close();
      server.closeAllConnections();
    },
  };
}
