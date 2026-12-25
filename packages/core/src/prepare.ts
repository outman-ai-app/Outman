import { randomUUID } from "node:crypto";
import { clean, execute } from "../../adapters/src/index.ts";
import { ensure, gitExe } from "./git.ts";
import { managedPath } from "./worktree.ts";
import type { Preparation, Spec, Task } from "./index.ts";

export function beginPreparation(specs: Spec[], runId?: string): Preparation {
  return {
    id: randomUUID(),
    runId,
    revision: 0,
    at: new Date().toISOString(),
    status: "running",
    steps: specs.map((spec) => ({ spec, status: "pending", output: "" })),
  };
}

export function endPreparation(plan: Preparation, status: string) {
  plan.end = new Date().toISOString();
  plan.status = status;
  for (const step of plan.steps) {
    if (step.status === "running") step.status = status;
    else if (step.status === "pending") step.status = "skipped";
  }
  plan.revision++;
}

export async function prepare(
  dir: string,
  project: { root: string; common: string },
  t: Task,
  plan: Preparation,
  signal: AbortSignal,
  publish: () => void,
) {
  let result = "passed";
  try {
    for (const step of plan.steps) {
      signal.throwIfAborted();
      const cwd = await managedPath(dir, project, t);
      signal.throwIfAborted();
      const { program, args, timeout } = step.spec;
      const exe =
        program === "node"
          ? process.execPath
          : program === "git"
            ? gitExe
            : program;
      ensure(exe, "GIT_MISSING");
      step.status = "running";
      publish();
      // Never expose an unfinished line. A credential can span multiple pipe reads.
      const pending = { out: "", err: "" };
      let text = "",
        next = 0;
      const preview = (s: string) =>
        s.length > 6000 ? "[truncated]\n" + s.slice(-6000) : s;
      let deferred: ReturnType<typeof setTimeout> | undefined;
      const flush = () => {
        deferred = undefined;
        if (signal.aborted) return;
        next = Date.now() + 300;
        step.output = text;
        publish();
      };
      const child = await execute(
        cwd,
        exe,
        args,
        timeout,
        signal,
        (chunk, stream) => {
          pending[stream] += chunk;
          const cut = pending[stream].lastIndexOf("\n") + 1;
          if (!cut) return;
          text = preview(text + clean(pending[stream].slice(0, cut)));
          pending[stream] = pending[stream].slice(cut);
          if (!deferred && !signal.aborted) {
            const delay = next - Date.now();
            if (delay <= 0) flush();
            else deferred = setTimeout(flush, delay);
          }
        },
      ).finally(() => clearTimeout(deferred));
      step.output = preview(
        text +
          clean(pending.out) +
          clean(pending.err) +
          (child.truncated ? "\n[truncated]" : ""),
      );
      step.exitCode = child.exitCode;
      step.durationMs = child.durationMs;
      result = step.status = child.status;
      if (result !== "passed") break;
    }
    if (result === "passed") await managedPath(dir, project, t);
  } catch (error) {
    result =
      error instanceof Error && /^[A-Z_]+$/.test(error.message)
        ? error.message
        : "failed";
  }
  if (signal.aborted)
    result = signal.reason === "timeout" ? "timeout" : "cancelled";
  endPreparation(plan, result);
}
