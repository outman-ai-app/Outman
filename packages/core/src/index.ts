import type { SchedulePolicy } from "./schedule.ts";
import type { Price, Limits } from "./cost.ts";
import { randomUUID } from "node:crypto";
import { writeFileSync, mkdirSync } from "node:fs";
import { join, win32 } from "node:path";
import { execute, clean } from "../../adapters/src/index.ts";
import { ensure, gitExe, hash, snapshot, type Tree } from "./git.ts";
export type Status =
  | "draft"
  | "queued"
  | "running"
  | "waiting_approval"
  | "stopping"
  | "cancelled"
  | "interrupted"
  | "failed"
  | "preparing"
  | "verifying"
  | "check_failed"
  | "needs_review"
  | "answered"
  | "accepted"
  | "budget_blocked";
export const busy = (s: Status) =>
  [
    "queued",
    "running",
    "waiting_approval",
    "stopping",
    "verifying",
    "preparing",
  ].includes(s);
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
export type Preparation = {
  id: string;
  runId?: string;
  at: string;
  end?: string;
  status: string;
  revision: number;
  steps: {
    spec: Spec;
    status: string;
    output: string;
    exitCode?: number | null;
    durationMs?: number;
  }[];
};
export type Run = {
  schedule?: SchedulePolicy;
  route?: { provider?: string; providerVersion?: number; model?: string };
  setup?: Spec[];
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
  preparation?: Preparation;
  autoRepair?: number;
  repairLimit?: number;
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
  pendingReport?: Report;
  specs: Spec[];
  criteria?: string[];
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
  criteria?: string[];
  confirmedCriteria?: number[];
  omitted?: { spec: Spec; reason: string }[];
  waiver?: { criteria: number[]; checks: string[]; reason: string };
  stopReason?: string;
  repairStop?: string;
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
  end?: string;
  evidence: string;
};
export function criteria(value: unknown): string[] {
  ensure(Array.isArray(value) && value.length <= 20, "INVALID_CRITERIA");
  const items = value.map((v) => {
    ensure(
      typeof v === "string" &&
        v.trim() &&
        v.length <= 300 &&
        !/[\x00-\x1f]/.test(v) &&
        clean(v) === v,
      "INVALID_CRITERIA",
    );
    return v.trim();
  });
  ensure(new Set(items).size === items.length, "INVALID_CRITERIA");
  return items;
}
export function projectChecks(value: unknown): Spec[] {
  ensure(Array.isArray(value) && value.length <= 8, "INVALID_CHECK");
  const specs = value.map((raw) => {
    ensure(
      raw &&
        typeof raw === "object" &&
        Object.keys(raw).every((k) =>
          ["program", "args", "timeout"].includes(k),
        ),
      "INVALID_CHECK",
    );
    const { program, args, timeout } = raw;
    ensure(
      typeof program === "string" &&
        program.length <= 1024 &&
        (program === "node" ||
          program === "git" ||
          (/^[a-z]:\\[^:*?"<>|\x00-\x1f]+\.exe$/i.test(program) &&
            win32.normalize(program) === program)),
      "INVALID_CHECK",
    );
    ensure(
      Array.isArray(args) &&
        args.length <= 64 &&
        args.every(
          (a) =>
            typeof a === "string" && a.length <= 2048 && !/[\x00-\x1f]/.test(a),
        ) &&
        args.join(" ").length <= 8192,
      "INVALID_CHECK",
    );
    const text = [program, ...args].join(" ");
    ensure(
      clean(text) === text &&
        !/--?(api[-_]?key|password|secret|token)\b/i.test(text),
      "CHECK_SECRET",
    );
    ensure(
      Number.isSafeInteger(timeout) &&
        timeout >= 1000 &&
        timeout <= 3600000 &&
        timeout % 1000 === 0,
      "INVALID_CHECK",
    );
    return {
      id: "custom-" + hash(JSON.stringify([program, args, timeout])),
      program,
      args,
      timeout,
    };
  });
  ensure(
    new Set(specs.map((s) => s.id)).size === specs.length,
    "INVALID_CHECK",
  );
  return specs;
}
export function definitions(ids: unknown, approved: Spec[] = []): Spec[] {
  ensure(
    Array.isArray(ids) &&
      ids.length <= 3 + approved.length &&
      new Set(ids).size === ids.length,
  );
  return ids.map((id) => {
    const custom = approved.find((spec) => spec.id === id);
    if (custom) return custom;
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
  checkpoint?: (pending: Report) => void,
) {
  const before = await snapshot(t, t.specs);
  const checks: Check[] = [];
  const report: Report = {
    id: randomUUID(),
    at: new Date().toISOString(),
    runId: t.runs.at(-1)?.id,
    snapshotId: before.snapshotId,
    head: before.head,
    files: before.files,
    criteria: t.criteria ?? [],
    checks,
    result: "interrupted",
    stale: false,
  };
  const remaining = (reason: string) =>
    t.specs.slice(checks.length).map((spec) => ({ spec, reason }));
  mkdirSync(join(dir, "evidence"), { recursive: true });
  for (const spec of inspectOnly ? [] : t.specs) {
    if (signal.aborted) break;
    // A crash cannot establish a result for the current command. Preserve only finished evidence.
    checkpoint?.({ ...report, omitted: remaining("interrupted") });
    const at = new Date().toISOString(),
      id = randomUUID(),
      evidence = "evidence/" + id + ".txt";
    const program =
      spec.program === "node"
        ? process.execPath
        : spec.program === "git"
          ? gitExe
          : spec.program;
    ensure(program, "GIT_MISSING");
    const r = await execute(
      t.worktree,
      program,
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
      end: new Date().toISOString(),
      status: r.status,
      exitCode: r.exitCode,
      durationMs: r.durationMs,
      output: text.slice(0, 12000),
      evidence,
    });
  }
  if (checks.length)
    checkpoint?.({ ...report, omitted: remaining("interrupted") });
  const after = await snapshot(t, t.specs);
  report.at = new Date().toISOString();
  report.stale = before.snapshotId !== after.snapshotId;
  report.omitted = remaining(
    signal.aborted
      ? signal.reason === "budget"
        ? "budget"
        : signal.reason === "timeout"
          ? "timeout"
          : "cancelled"
      : "read-only",
  );
  report.result = signal.aborted
    ? "cancelled"
    : report.omitted.length
      ? "skipped"
      : !checks.length
        ? "unconfigured"
        : checks.every((c) => c.status === "passed")
          ? "passed"
          : "failed";
  if (signal.aborted)
    report.stopReason =
      signal.reason === "budget"
        ? "budget"
        : signal.reason === "timeout"
          ? "timeout"
          : "cancelled";
  return report;
}
