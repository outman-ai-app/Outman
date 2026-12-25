import { spawn } from "node:child_process";
import { existsSync, realpathSync } from "node:fs";
import { delimiter, join, isAbsolute } from "node:path";
function variable(key: string) {
  return process.env[
    Object.keys(process.env).find(
      (k) => k.toLowerCase() === key.toLowerCase(),
    ) ?? key
  ];
}
export const env: NodeJS.ProcessEnv = {};
for (const key of [
  "SystemRoot",
  "WINDIR",
  "TEMP",
  "TMP",
  "USERPROFILE",
  "LOCALAPPDATA",
  "APPDATA",
  "HOME",
  "ComSpec",
  "PATHEXT",
  "ProgramFiles",
  "ProgramFiles(x86)",
])
  if (variable(key)) env[key] = variable(key);
const dirs = (variable("PATH") || "")
  .split(delimiter)
  .filter((d) => isAbsolute(d) && !d.startsWith("\\\\"));
env.PATH = dirs.join(delimiter);
export function locate(name: string) {
  const candidates = isAbsolute(name)
    ? [name]
    : dirs.flatMap((d) => [join(d, name + ".exe"), join(d, name)]);
  for (const file of candidates)
    if (existsSync(file) && /\.exe$/i.test(file)) return realpathSync(file);
}
export function clean(text: string) {
  return text.replace(
    /(?:Bearer\s+|sk-|(?:api[_-]?key|secret|token|password)\s*[:=]\s*)[^\s,;]+/gi,
    "[redacted]",
  );
}
export async function execute(
  cwd: string,
  exe: string,
  args: string[],
  timeout = 30000,
  signal?: AbortSignal,
  onData?: (s: string, stream: "out" | "err") => void,
  environment: NodeJS.ProcessEnv = env,
) {
  const start = Date.now();
  let out = "",
    err = "",
    truncated = false,
    timedOut = false,
    missing = false;
  const child = spawn(exe, args, {
    cwd,
    env: { ...environment, GIT_TERMINAL_PROMPT: "0", GIT_OPTIONAL_LOCKS: "0" },
    shell: false,
    windowsHide: true,
    stdio: ["ignore", "pipe", "pipe"],
  });
  const kill = () => {
    if (child.pid && !child.killed) {
      const killer = spawn(
        join(env.SystemRoot!, "System32", "taskkill.exe"),
        ["/PID", String(child.pid), "/T", "/F"],
        { env, windowsHide: true, stdio: "ignore" },
      );
      killer.on("error", () => child.kill());
      killer.on("exit", (code) => {
        if (code) child.kill();
      });
    }
  };
  const timer = setTimeout(() => {
    timedOut = true;
    kill();
  }, timeout);
  signal?.addEventListener("abort", kill, { once: true });
  if (signal?.aborted) kill();
  for (const stream of [child.stdout, child.stderr])
    stream.setEncoding("utf8").on("data", (chunk: string) => {
      if (out.length + err.length > 2000000) {
        truncated = true;
        return;
      }
      if (stream === child.stdout) out += chunk;
      else err += chunk;
      onData?.(chunk, stream === child.stdout ? "out" : "err");
    });
  child.on("error", () => {
    missing = true;
  });
  const exitCode = await new Promise<number | null>((resolve) =>
    child.once("close", resolve),
  );
  clearTimeout(timer);
  signal?.removeEventListener("abort", kill);
  const status = signal?.aborted
    ? "cancelled"
    : timedOut
      ? "timeout"
      : missing
        ? "missing"
        : exitCode === 0
          ? "passed"
          : "failed";
  return {
    status,
    exitCode,
    durationMs: Date.now() - start,
    out,
    err,
    truncated,
  };
}
