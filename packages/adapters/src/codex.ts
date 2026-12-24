import type { RunOptions } from "../../core/src/index.ts";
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
export type Input = Partial<RunOptions> & {
  cwd: string;
  message: string;
  session?: string;
  model?: string;
  gateway?: { base: string; key: string };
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
export type CodexAuth = "chatgpt" | "api_key" | "signed_out" | "unknown";
export function classifyCodexAuth(output: string, status: string): CodexAuth {
  const text = output.toLowerCase();
  if (/not logged in|not authenticated|no authentication/.test(text))
    return "signed_out";
  if (/api key|apikey/.test(text)) return "api_key";
  if (/chatgpt|openai account|logged in/.test(text) && status === "passed")
    return "chatgpt";
  return "unknown";
}
async function codexAuth(file: string, cwd: string): Promise<CodexAuth> {
  const result = await execute(cwd, file, ["login", "status"], 6000);
  return classifyCodexAuth(result.out + "\n" + result.err, result.status);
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
    auth:
      id === "codex" && file && available
        ? await codexAuth(file, cwd)
        : "unknown",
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
  const gateway = input.gateway;
  if (gateway)
    args = [
      ...args,
      "-c",
      'model_provider="outman"',
      "-c",
      // A failed stream may already be billable. Let the user decide on retry.
      'model_providers.outman={name="outman",wire_api="responses",request_max_retries=0,stream_max_retries=0,base_url=' +
        JSON.stringify(gateway.base) +
        ',env_key="OUTMAN_RUN_KEY"}',
    ];
  const child = spawn(exe, args, {
    cwd: input.cwd,
    env: gateway ? { ...env, OUTMAN_RUN_KEY: gateway.key } : env,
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
  const delivered = new Set<string>();
  const approvals = new Set<number | string>();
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
    capabilities: { experimentalApi: !!input.collaborationMode },
  });
  try {
    for await (const line of lines) {
      if (line.length > 4000000) throw Error("LINE_TOO_LONG");
      let m;
      try {
        m = JSON.parse(line);
      } catch {
        throw Error(initialized ? "AGENT_PROTOCOL" : "HANDSHAKE_FAILED");
      }
      if (!m || typeof m !== "object" || Array.isArray(m))
        throw Error(initialized ? "AGENT_PROTOCOL" : "HANDSHAKE_FAILED");
      const p = m.params ?? {};
      if (!m.method) {
        // Each process runs one turn. Replayed responses must never replace it.
        const expected = !initialized ? 1 : !thread ? 2 : !turn ? 3 : undefined;
        if (expected === undefined || m.id !== expected) continue;
        if (m.error)
          throw Error(initialized ? "AGENT_ERROR" : "HANDSHAKE_FAILED");
        if (m.id === 1 && !initialized) {
          if (typeof m.result?.userAgent !== "string")
            throw Error("HANDSHAKE_FAILED");
          initialized = true;
          write({ method: "initialized", params: {} });
          if (handshakeOnly) {
            done = true;
            break;
          }
          const params = {
            cwd: input.cwd,
            model: input.model,
            ...(gateway ? { modelProvider: "outman" } : {}),
            sandbox:
              input.permissionMode === "read-only"
                ? "read-only"
                : input.permissionMode === "full-access"
                  ? "danger-full-access"
                  : "workspace-write",
            approvalPolicy:
              input.permissionMode === "read-only" ||
              input.permissionMode === "full-access"
                ? "never"
                : "on-request",
            ...(input.permissionMode
              ? {
                  approvalsReviewer:
                    input.permissionMode === "auto-review"
                      ? "auto_review"
                      : "user",
                }
              : {}),
            ...(input.fastMode !== undefined
              ? { serviceTier: input.fastMode ? "priority" : "default" }
              : {}),
          };
          if (input.session)
            send(2, "thread/resume", { ...params, threadId: input.session });
          else send(2, "thread/start", params);
        } else if (m.id === 2 && initialized && !thread) {
          thread = m.result?.thread?.id;
          if (
            typeof thread !== "string" ||
            !thread ||
            (input.session && thread !== input.session)
          )
            throw Error("SESSION_CHANGED");
          if (input.fastMode && m.result.serviceTier !== "priority")
            throw Error("FAST_MODE_UNAVAILABLE");
          const sandbox = m.result.sandbox?.type;
          if (
            input.permissionMode &&
            (input.permissionMode === "read-only"
              ? sandbox !== "readOnly" || m.result.approvalPolicy !== "never"
              : input.permissionMode === "full-access"
                ? sandbox !== "dangerFullAccess" ||
                  m.result.approvalPolicy !== "never"
                : !["workspaceWrite", "readOnly"].includes(sandbox) ||
                  m.result.approvalPolicy !== "on-request")
          )
            throw Error("PERMISSION_UNAVAILABLE");
          if (
            input.permissionMode === "auto-review" &&
            !["auto_review", "guardian_subagent"].includes(
              m.result.approvalsReviewer,
            )
          )
            throw Error("PERMISSION_UNAVAILABLE");
          const model = input.model ?? m.result.model;
          if (input.collaborationMode === "plan" && !model)
            throw Error("MODEL_UNAVAILABLE");
          h.session(thread);
          send(3, "turn/start", {
            threadId: thread,
            input: [{ type: "text", text: input.message, text_elements: [] }],
            ...(input.reasoningEffort ? { effort: input.reasoningEffort } : {}),
            ...(input.fastMode !== undefined
              ? { serviceTierForTurn: input.fastMode ? "priority" : "default" }
              : {}),
            ...(input.collaborationMode && model
              ? {
                  collaborationMode: {
                    mode: input.collaborationMode,
                    settings: {
                      model,
                      reasoning_effort: input.reasoningEffort ?? null,
                      developer_instructions:
                        input.collaborationMode === "plan"
                          ? "Inspect without making changes. Provide a decision-complete implementation plan in <proposed_plan> tags. When clarification is required, ask questions in your chat reply and wait for the next turn. Do not call request_user_input."
                          : null,
                    },
                  },
                }
              : {}),
          });
        } else if (m.id === 3) {
          turn = m.result?.turn?.id;
          if (typeof turn !== "string" || !turn) throw Error("AGENT_PROTOCOL");
          clearTimeout(timeout);
        }
        continue;
      }
      const current = !!thread && !!turn && p.threadId === thread;
      if (m.id !== undefined) {
        if (
          [
            "item/commandExecution/requestApproval",
            "item/fileChange/requestApproval",
          ].includes(m.method)
        ) {
          if (
            !current ||
            p.turnId !== turn ||
            input.signal.aborted ||
            input.permissionMode === "read-only"
          ) {
            write({ id: m.id, result: { decision: "decline" } });
            continue;
          }
          if (approvals.has(m.id)) continue;
          approvals.add(m.id);
          const decide = async () => {
            let ok = false;
            try {
              ok = await h.approve(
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
              );
            } catch {
              // A failed prompt cannot grant permission.
            }
            if (!done)
              write({
                id: m.id,
                result: {
                  decision: ok && !input.signal.aborted ? "accept" : "decline",
                },
              });
          };
          void decide();
        } else
          write({
            id: m.id,
            error: { code: -32601, message: "Unsupported request" },
          });
        continue;
      }
      if (!current) continue;
      if (m.method === "turn/completed") {
        if (
          p.turn?.id !== turn ||
          (p.turnId !== undefined && p.turnId !== turn)
        )
          continue;
        interrupted = p.turn.status === "interrupted";
        done = p.turn.status === "completed" || interrupted;
        if (!done) throw Error("TURN_FAILED");
        break;
      }
      if (p.turnId !== turn) continue;
      // Final usage may arrive while interrupt is pending.
      if (input.signal.aborted && m.method !== "thread/tokenUsage/updated")
        continue;
      switch (m.method) {
        case "item/plan/delta":
        case "item/agentMessage/delta":
          if (typeof p.delta === "string" && p.delta) {
            delivered.add(p.itemId ?? "");
            h.text(clean(p.delta));
          }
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
          // Some versions only send the completed message, others replay streamed text.
          if (
            m.method === "item/completed" &&
            ["agentMessage", "plan"].includes(p.item?.type) &&
            typeof p.item.text === "string" &&
            !delivered.has(p.item.id ?? "") &&
            !delivered.has("")
          ) {
            delivered.add(p.item.id ?? "");
            h.text(clean(p.item.text));
          }
          if (
            typeof p.item?.type === "string" &&
            !["agentMessage", "plan", "reasoning", "userMessage"].includes(
              p.item.type,
            )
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
      }
    }
  } catch (error) {
    child.kill();
    throw error;
  } finally {
    clearTimeout(timeout);
    input.signal.removeEventListener("abort", abort);
    if (deadline) clearTimeout(deadline);
    child.stdin.end();
    // The protocol is finished. A Git helper can inherit the Windows pipe
    // handles and keep the "close" event pending after Codex itself exits.
    child.stdout.destroy();
    child.stderr.destroy();
    const timer = setTimeout(() => child.kill(), 1500);
    await closed;
    clearTimeout(timer);
  }
  if (!done) throw Error(initialized ? "AGENT_EXIT" : "HANDSHAKE_FAILED");
  if (interrupted || input.signal.aborted) throw Error("INTERRUPTED");
}
