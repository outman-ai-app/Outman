import { spawn } from "node:child_process";
import { createInterface } from "node:readline";
import { join } from "node:path";
import { clean, env, locate, execute } from "./index.ts";
export type AgentHooks = {
  text: (s: string) => void;
  activity?: (
    phase: "start" | "end" | "output",
    name: string,
    text?: string,
    itemId?: string,
  ) => void;
  session: (s: string) => void;
  approve: (native: string, summary: string) => Promise<boolean>;
  usage: (key: string, data: Record<string, number>) => void;
};
export type Input = {
  cwd: string;
  message: string;
  session?: string;
  model?: string;
  signal: AbortSignal;
};
const selected = new Map<string, string>();
export function chooseBinary(name: string, path: string) {
  if (
    !["codex", "claude"].includes(name) ||
    !path.toLowerCase().endsWith("\\" + name + ".exe") ||
    locate(path) !== path
  )
    throw Error("INVALID_CLI");
  selected.set(name, path);
}
export function binary(name: string) {
  return (
    selected.get(name) ??
    locate(name) ??
    (name === "codex" && env.APPDATA
      ? locate(
          join(
            env.APPDATA,
            "npm/node_modules/@openai/codex/node_modules/@openai/codex-win32-x64/vendor/x86_64-pc-windows-msvc/bin/codex.exe",
          ),
        )
      : undefined)
  );
}
export async function probe(id: string, cwd: string) {
  const file = binary(id);
  const result = file ? await execute(cwd, file, ["--version"], 6000) : null;
  const available = result?.status === "passed" && /\d+\.\d+/.test(result.out);
  return {
    id,
    available,
    version: clean(result?.out.trim() ?? "").slice(0, 120),
    reason: available ? "" : "CLI_MISSING",
    capabilities:
      id === "codex"
        ? ["resume", "interrupt", "approval", "tokenUsage"]
        : ["resume", "interrupt", "tokenUsage"],
  };
}
export async function codex(
  input: Input,
  h: AgentHooks,
  exe = binary("codex"),
  args = ["app-server", "--listen", "stdio://"],
  handshakeOnly = false,
) {
  if (!exe) throw Error("CLI_MISSING");
  input.signal.throwIfAborted();
  const child = spawn(exe, args, {
    cwd: input.cwd,
    env,
    windowsHide: true,
    shell: false,
    stdio: "pipe",
  });
  const closed = new Promise<void>((resolve) =>
    child.once("close", () => resolve()),
  );
  const write = (obj: unknown) => {
    if (child.stdin.writable) child.stdin.write(JSON.stringify(obj) + "\n");
  };
  const send = (id: number, method: string, params: unknown) =>
    write({ id, method, params });
  let thread = "",
    turn = "",
    done = false,
    initialized = false,
    interrupted = false,
    deadline: NodeJS.Timeout | undefined;
  const abort = () => {
    if (turn) send(4, "turn/interrupt", { threadId: thread, turnId: turn });
    else child.kill();
    deadline = setTimeout(() => child.kill(), 5000);
  };
  input.signal.addEventListener("abort", abort, { once: true });
  child.stdin.on("error", () => {});
  child.on("error", () => {});
  child.stderr.resume();
  const timeout = setTimeout(() => child.kill(), 20000);
  const lines = createInterface({ input: child.stdout, crlfDelay: Infinity });
  send(1, "initialize", {
    clientInfo: { name: "agent_workspace", version: "0.1.0" },
    capabilities: { experimentalApi: false },
  });
  try {
    for await (const line of lines) {
      if (line.length > 4000000) throw Error("LINE_TOO_LONG");
      const m = JSON.parse(line),
        p = m.params ?? {};
      if (!m.method) {
        if (m.error)
          throw Error(initialized ? "AGENT_ERROR" : "HANDSHAKE_FAILED");
        if (m.id === 1 && !initialized) {
          initialized = true;
          write({ method: "initialized", params: {} });
          if (handshakeOnly) {
            done = true;
            break;
          }
          const params = {
            cwd: input.cwd,
            model: input.model,
            sandbox: "workspace-write",
            approvalPolicy: "on-request",
          };
          if (input.session)
            send(2, "thread/resume", { ...params, threadId: input.session });
          else send(2, "thread/start", params);
        } else if (m.id === 2 && initialized && !thread) {
          thread = m.result.thread.id;
          if (!thread || (input.session && thread !== input.session))
            throw Error("SESSION_CHANGED");
          h.session(thread);
          send(3, "turn/start", {
            threadId: thread,
            input: [{ type: "text", text: input.message, text_elements: [] }],
          });
        } else if (m.id === 3) {
          turn = m.result.turn.id;
          clearTimeout(timeout);
        }
        continue;
      }
      if (
        (p.threadId && p.threadId !== thread) ||
        (turn && p.turnId && p.turnId !== turn)
      )
        continue;
      if (m.id !== undefined) {
        if (
          [
            "item/commandExecution/requestApproval",
            "item/fileChange/requestApproval",
          ].includes(m.method) &&
          thread &&
          p.threadId === thread &&
          turn &&
          p.turnId === turn
        ) {
          void h
            .approve(
              String(m.id),
              clean(
                JSON.stringify({
                  method: m.method,
                  command: p.command,
                  reason: p.reason,
                  cwd: p.cwd,
                  itemId: p.itemId,
                }),
              ).slice(0, 4000),
            )
            .then((ok) => {
              if (!done)
                write({
                  id: m.id,
                  result: {
                    decision:
                      ok && !input.signal.aborted ? "accept" : "decline",
                  },
                });
            });
        } else
          write({
            id: m.id,
            error: { code: -32601, message: "Unsupported request" },
          });
        continue;
      }
      switch (m.method) {
        case "item/agentMessage/delta":
          if (typeof p.delta === "string") h.text(clean(p.delta));
          break;
        case "item/commandExecution/outputDelta":
          if (typeof p.delta === "string")
            h.activity?.(
              "output",
              "commandExecution",
              clean(p.delta),
              p.itemId,
            );
          break;
        case "item/started":
        case "item/completed":
          if (
            typeof p.item?.type === "string" &&
            !["agentMessage", "reasoning", "userMessage"].includes(p.item.type)
          )
            h.activity?.(
              m.method === "item/started" ? "start" : "end",
              p.item.type,
              undefined,
              p.item.id,
            );
          break;
        case "thread/tokenUsage/updated":
          if (p.tokenUsage?.total) h.usage(p.turnId, p.tokenUsage.total);
          break;
        case "turn/completed":
          if (thread && turn && p.turn?.id === turn) {
            interrupted = p.turn.status === "interrupted";
            done = p.turn.status === "completed" || interrupted;
            if (!done) throw Error("TURN_FAILED");
          }
          break;
      }
      if (done) break;
    }
  } finally {
    clearTimeout(timeout);
    input.signal.removeEventListener("abort", abort);
    if (deadline) clearTimeout(deadline);
    child.stdin.end();
    const timer = setTimeout(() => child.kill(), 1500);
    await closed;
    clearTimeout(timer);
  }
  if (!done) throw Error(initialized ? "AGENT_EXIT" : "HANDSHAKE_FAILED");
  if (interrupted || input.signal.aborted) throw Error("INTERRUPTED");
}
