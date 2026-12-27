import { spawn } from "node:child_process";
import { createInterface } from "node:readline";
import { clean, env } from "./index.ts";
import { binary, type AgentHooks, type Input } from "./codex.ts";
export function endpoint(value: string) {
  if (
    !/^https?:\/\//i.test(value) ||
    /[\s\\?#]/.test(value) ||
    !URL.canParse(value)
  )
    throw Error("INVALID_ENDPOINT");
  const u = new URL(value);
  if (
    u.username ||
    u.password ||
    u.search ||
    u.hash ||
    !(
      u.protocol === "https:" ||
      (u.hostname === "127.0.0.1" && u.protocol === "http:")
    )
  )
    throw Error("INVALID_ENDPOINT");
  return u.href.replace(/\/$/, "");
}
export type Channel = { base: string; model: string; key: string };
export function channelEnv(provider?: Channel) {
  return provider
    ? {
        ...env,
        ANTHROPIC_BASE_URL: endpoint(provider.base),
        ANTHROPIC_API_KEY: provider.key,
        ANTHROPIC_MODEL: provider.model,
        CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC: "1",
      }
    : { ...env };
}
export async function claude(
  input: Input,
  h: AgentHooks,
  provider?: Channel,
  exe = binary("claude"),
  prefix: string[] = [],
) {
  if (!exe) throw Error("CLI_MISSING");
  input.signal.throwIfAborted();
  const args = [
    ...prefix,
    "-p",
    "--output-format",
    "stream-json",
    "--verbose",
    "--include-partial-messages",
    "--permission-mode",
    input.chat ? "dontAsk" : "manual",
  ];
  if (!input.chat)
    args.push(
      "--input-format",
      "stream-json",
      "--permission-prompt-tool",
      "stdio",
      "--restricted",
      "--strict-mcp-config",
    );
  if (input.chat)
    args.push(
      "--tools",
      "",
      "--strict-mcp-config",
      "--no-session-persistence",
      "--setting-sources",
      "",
    );
  const plan = input.schedule;
  const planTools = ["Read", "Glob", "Grep"];
  if (plan) {
    if (plan.scope >= 1) planTools.push("Edit", "Write", "NotebookEdit");
    if (plan.scope === 2) planTools.push("Bash");
    if (plan.network) planTools.push("WebFetch", "WebSearch");
    if (plan.children) planTools.push("Agent");
    args.push("--tools",planTools.join(","));
    // Never turn an external read allowance into a writable working directory.
    if (plan.roots.length) {
      if (plan.scope === 0) for (const path of plan.roots) args.push("--add-dir",path);
      args.push("--append-system-prompt","Read-only reference directories (JSON paths). Never modify their contents. " + JSON.stringify(plan.roots));
    }
  }
  if (input.session) args.push("--resume", input.session);
  if (provider) args.push("--model", provider.model);
  const child = spawn(exe, args, {
    cwd: input.cwd,
    env: input.chat
      ? {
          ...channelEnv(provider),
          HOME: input.cwd,
          USERPROFILE: input.cwd,
          CLAUDE_CONFIG_DIR: input.cwd,
        }
      : channelEnv(provider),
    stdio: "pipe",
    shell: false,
    windowsHide: true,
  });
  const closed = new Promise<number | null>((resolve) =>
    child.once("close", resolve),
  );
  child.on("error", () => {});
  child.stderr.resume();
  child.stdin.on("error", () => {});
  const send = (frame: unknown) => {
    if (child.stdin.writable) child.stdin.write(JSON.stringify(frame) + "\n");
  };
  if (input.chat) child.stdin.end(input.message);
  else
    send({
      type: "user",
      message: { role: "user", content: input.message },
      parent_tool_use_id: null,
    });
  const approvals = new Set<string>();
  let currentSession = input.session;
  async function decide(id: string, request: Record<string, unknown>) {
    let approved = false;
    if (
      !input.chat &&
      !input.signal.aborted &&
      request?.subtype === "can_use_tool" &&
      typeof request.tool_name === "string" &&
      (!plan || planTools.includes(request.tool_name)) &&
      request.input &&
      typeof request.input === "object" &&
      !Array.isArray(request.input)
    ) {
      const summary = clean(
        JSON.stringify({ tool: request.tool_name, input: request.input }),
      );
      try {
        if (summary.length <= 4000) approved = await h.approve(id, summary);
      } catch {
        /* Missing host consent always denies the operation. */
      }
    }
    send({
      type: "control_response",
      response: {
        subtype: "success",
        request_id: id,
        response:
          approved && !input.signal.aborted
            ? { behavior: "allow", updatedInput: request.input }
            : { behavior: "deny", message: "Permission denied by Outman" },
      },
    });
  }
  const stop = () => child.kill();
  input.signal.addEventListener("abort", stop, { once: true });
  let streamed = false,
    success = false;
  const seen = new Set<string>();
  // Claude Code can emit an assistant snapshot per content block before
  // message_delta supplies the final cumulative output count.
  let pending: { id: string; usage?: Record<string, number> } | undefined;
  const billed = new Set<string>();
  function record(id: string, usage?: Record<string, number>) {
    if (!usage || billed.has(id)) return;
    billed.add(id);
    h.usage(id, usage);
  }
  function finishMessage() {
    if (pending) record(pending.id, pending.usage);
    pending = undefined;
    streamed = false;
  }
  try {
    for await (const line of createInterface({
      input: child.stdout,
      crlfDelay: Infinity,
    })) {
      if (line.length > 4000000) throw Error("LINE_TOO_LONG");
      const m = JSON.parse(line);
      if (m.type === "control_request") {
        if (
          typeof m.request_id !== "string" ||
          !m.request_id ||
          m.request_id.length > 128
        )
          throw Error("AGENT_PROTOCOL");
        if (!approvals.has(m.request_id)) {
          approvals.add(m.request_id);
          void decide(m.request_id, m.request);
        }
        continue;
      }
      if (
        m.type === "system" &&
        m.subtype === "init" &&
        typeof m.session_id === "string"
      ) {
        if (currentSession && currentSession !== m.session_id)
          throw Error("SESSION_CHANGED");
        currentSession = m.session_id;
        h.session(m.session_id);
      }
      if (m.type === "stream_event") {
        const event = m.event;
        if (event?.type === "message_start" && event.message?.id) {
          finishMessage();
          pending = { id: event.message.id, usage: event.message.usage };
        } else if (event?.type === "message_delta" && pending && event.usage) {
          pending.usage = { ...pending.usage, ...event.usage };
        } else if (event?.type === "message_stop") finishMessage();
        else if (event?.delta?.type === "text_delta") {
          streamed = true;
          h.text(clean(event.delta.text));
        }
      }
      if (m.type === "assistant" && m.message?.id && !seen.has(m.message.id)) {
        const msg = m.message;
        seen.add(msg.id);
        for (const item of msg.content ?? [])
          if (item.type === "tool_use" && typeof item.name === "string")
            h.activity?.("start", item.name, undefined, item.id);
        if (!streamed)
          for (const item of msg.content ?? [])
            if (item.type === "text") h.text(clean(item.text));
        streamed = false;
        if (pending && pending.id === msg.id) {
          if (msg.usage) pending.usage = { ...msg.usage, ...pending.usage };
        } else record(msg.id, msg.usage);
      }
      if (m.type === "user" && Array.isArray(m.message?.content))
        for (const item of m.message.content)
          if (item.type === "tool_result")
            h.activity?.(
              "end",
              "tool",
              undefined,
              item.tool_use_id,
              item.is_error ? { failed: true } : undefined,
            );
      if (m.type === "result") {
        child.stdin.end();
        success = m.subtype === "success" && !m.is_error;
        finishMessage();
        if (!billed.size && m.uuid) record(m.uuid, m.usage);
      }
    }
  } finally {
    input.signal.removeEventListener("abort", stop);
    if (!success) child.kill();
    finishMessage();
  }
  const code = await closed;
  input.signal.throwIfAborted();
  if (code !== 0 || !success) throw Error("CLAUDE_FAILED");
}
