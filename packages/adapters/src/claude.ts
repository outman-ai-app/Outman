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
    "dontAsk",
  ];
  if (input.chat)
    args.push(
      "--tools",
      "",
      "--strict-mcp-config",
      "--no-session-persistence",
      "--setting-sources",
      "",
    );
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
  child.stdin.end(input.message);
  const stop = () => child.kill();
  input.signal.addEventListener("abort", stop, { once: true });
  let streamed = false,
    success = false;
  const seen = new Set<string>();
  try {
    for await (const line of createInterface({
      input: child.stdout,
      crlfDelay: Infinity,
    })) {
      const m = JSON.parse(line);
      if (
        m.type === "system" &&
        m.subtype === "init" &&
        typeof m.session_id === "string"
      )
        h.session(m.session_id);
      if (m.type === "stream_event" && m.event?.delta?.type === "text_delta") {
        streamed = true;
        h.text(clean(m.event.delta.text));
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
        if (msg.usage) h.usage(msg.id, msg.usage);
      }
      if (m.type === "user" && Array.isArray(m.message?.content))
        for (const item of m.message.content)
          if (item.type === "tool_result")
            h.activity?.("end", "tool", undefined, item.tool_use_id);
      if (m.type === "result") {
        success = m.subtype === "success" && !m.is_error;
        if (!seen.size && m.usage && m.uuid) h.usage(m.uuid, m.usage);
      }
    }
  } finally {
    input.signal.removeEventListener("abort", stop);
    if (!success) child.kill();
  }
  const code = await closed;
  input.signal.throwIfAborted();
  if (code !== 0 || !success) throw Error("CLAUDE_FAILED");
}
