import type { Price, Limits } from "./cost.ts";
import { randomUUID } from "node:crypto";
import { writeFileSync, mkdirSync } from "node:fs";
import { join } from "node:path";
import { execute, clean } from "../../adapters/src/index.ts";
import { ensure, snapshot, type Tree } from "./git.ts";
export type Status =
  | "draft"
  | "queued"
  | "running"
  | "waiting_approval"
  | "stopping"
  | "cancelled"
  | "interrupted"
  | "failed"
  | "verifying"
  | "check_failed"
  | "needs_review"
  | "answered"
  | "accepted"
  | "budget_blocked";
export const busy = (s: Status) =>
  ["queued", "running", "waiting_approval", "stopping", "verifying"].includes(
    s,
  );
export type Spec = {
  id: string;
  program: string;
  args: string[];
  timeout: number;
};
export const reasoningEfforts = [
  "none",
  "minimal",
  "low",
  "medium",
  "high",
  "xhigh",
  "max",
  "ultra",
  "persistent",
] as const;
export type RunOptions = {
  reasoningEffort?: (typeof reasoningEfforts)[number];
  fastMode: boolean;
  permissionMode:
    "read-only" | "workspace-write" | "auto-review" | "full-access";
  collaborationMode: "default" | "plan";
};
export type Run = {
  options?: RunOptions;
  price?: Price;
  id: string;
  parent?: string;
  at: string;
  end?: string;
  status: Status;
  message: string;
  repair: boolean;
  session?: string;
  error?: string;
  usage?: { key: string; raw: Record<string, number> }[];
};
export type Approval = {
  id: string;
  native: string;
  summary: string;
  runId: string;
  expires: number;
  decision?: string;
};
export type Task = Tree & {
  autoRepair?: number;
  limits?: Limits;
  price?: Price;
  notices?: string[];
  provider?: string;
  providerVersion?: number;
  model?: string;
  approvals?: Approval[];
  id: string;
  version: number;
  projectId: string;
  goal: string;
  title: string;
  agent: string;
  mode: string;
  status: Status;
  runs: Run[];
  reports: Report[];
  specs: Spec[];
  archived: boolean;
  log: string[];
};
export type Report = {
  id: string;
  runId?: string;
  at: string;
  snapshotId: string;
  head: string;
  files: string[];
  checks: Check[];
  result: string;
  review?: string;
  stale: boolean;
};
export type Check = {
  id: string;
  status: string;
  exitCode: number | null;
  output: string;
  durationMs: number;
  spec: Spec;
  at: string;
  evidence: string;
};
export function definitions(ids: unknown): Spec[] {
  ensure(
    Array.isArray(ids) && ids.length <= 3 && new Set(ids).size === ids.length,
  );
  return ids.map((id) => {
    ensure(
      ["node-test", "node-version", "git-status"].includes(id),
      "UNKNOWN_CHECK",
    );
    return {
      id,
      program: id === "git-status" ? "git" : "node",
      args:
        id === "git-status"
          ? ["status", "--short"]
          : [id === "node-test" ? "--test" : "--version"],
      timeout: 60000,
    };
  });
}
export async function check(
  t: Task,
  dir: string,
  signal: AbortSignal,
  inspectOnly = false,
) {
  const before = await snapshot(t, t.specs);
  const checks: Check[] = [];
  mkdirSync(join(dir, "evidence"), { recursive: true });
  for (const spec of inspectOnly ? [] : t.specs) {
    const at = new Date().toISOString(),
      id = randomUUID(),
      evidence = "evidence/" + id + ".txt";
    const r = await execute(
      t.worktree,
      spec.program === "node" ? process.execPath : spec.program,
      spec.args,
      spec.timeout,
      signal,
    );
    const text = clean(r.out + r.err) + (r.truncated ? "\n[truncated]" : "");
    writeFileSync(join(dir, evidence), text);
    checks.push({
      id,
      spec,
      at,
      status: r.status,
      exitCode: r.exitCode,
      durationMs: r.durationMs,
      output: text.slice(0, 12000),
      evidence,
    });
    if (signal.aborted) break;
  }
  const after = await snapshot(t, t.specs);
  const result = !checks.length
    ? "unconfigured"
    : checks.every((c) => c.status === "passed")
      ? "passed"
      : "failed";
  const report: Report = {
    id: randomUUID(),
    at: new Date().toISOString(),
    runId: t.runs.at(-1)?.id,
    snapshotId: before.snapshotId,
    head: before.head,
    files: before.files,
    checks,
    result,
    stale: before.snapshotId !== after.snapshotId,
  };
  return report;
}
