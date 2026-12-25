import { clean } from "../../adapters/src/index.ts";
import { busy, type Task } from "./index.ts";
import { effective, period, totals, type Ledger } from "./cost.ts";

type Costs = { ledger: Ledger; days: Record<string, number>; month?: number };
type Reason = "approval" | "checks" | "budget" | "interrupted" | "review";
const order: Reason[] = [
  "approval",
  "checks",
  "interrupted",
  "review",
  "budget",
];

function excerpt(text: string) {
  const lines = clean(text)
    .replace(/\x1b\[[0-9;]*m/g, "")
    .split(/\r?\n/)
    .map((s) => s.trim())
    .filter(Boolean);
  const difference = lines.find((line) => line.includes("!=="));
  if (difference) return difference.slice(0, 360);
  const key = lines.findIndex((line) =>
    /error|assert|failed|失败|错误|not ok/i.test(line),
  );
  return lines
    .slice(Math.max(0, key), Math.max(0, key) + 3)
    .join("  ")
    .slice(0, 360);
}

// Derived only from the current snapshot. Never consume budget alerts while reading.
export function inbox(tasks: Task[], costs: Costs, at: string) {
  const date = period(at),
    today = [],
    spent = new Map<string, number>();
  const add = (key: string, n: number) =>
    spent.set(key, (spent.get(key) ?? 0) + n);
  for (const e of costs.ledger.entries) {
    const n = effective(e) ?? 0,
      when = period(e.at);
    add("task:" + e.taskId, n);
    if (when.month === date.month) add("month:" + date.month, n);
    if (when.day === date.day) {
      today.push(e);
      add("day:" + e.projectId + date.day, n);
    }
  }
  const counts = {
    approval: 0,
    checks: 0,
    budget: 0,
    interrupted: 0,
    review: 0,
  };
  let running = 0;
  const cards = tasks
    .flatMap((t) => {
      if (t.archived || t.cleanedAt) return [];
      const run = t.runs.at(-1),
        report = t.reports.at(-1);
      const requests =
        t.status === "waiting_approval"
          ? (t.approvals ?? []).filter(
              (a) =>
                !a.decision &&
                a.runId === run?.id &&
                a.expires > Date.parse(at),
            )
          : [];
      const reasons: Reason[] = [];
      if (requests.length) reasons.push("approval");
      else if (busy(t.status) && t.status !== "waiting_approval") running++;
      const timeout = t.notices?.includes("TIMEOUT") === true;
      const retryLimit =
        t.status === "check_failed" &&
        !!t.limits?.retries &&
        t.runs.filter((r) => r.repair).length >= t.limits.retries;
      const autoLimit =
        t.status === "check_failed" &&
        !!t.autoRepair &&
        t.runs.filter((r) => r.repair).length >= t.autoRepair;
      const budgets = [];
      for (const [scope, key, cap] of [
        ["task", "task:" + t.id, t.limits?.task],
        ["day", "day:" + t.projectId + date.day, costs.days[t.projectId]],
        ["month", "month:" + date.month, costs.month],
      ] as const) {
        if (!cap) continue;
        const micros = spent.get(key) ?? 0;
        const pct =
          micros >= cap
            ? 100
            : BigInt(micros) * 100n >= BigInt(cap) * 80n
              ? 80
              : 0;
        if (
          pct &&
          (t.notices?.some((n) => n === key + ":80" || n === key + ":100") ||
            (pct === 100 && t.status === "budget_blocked"))
        )
          budgets.push({ scope, pct, micros, cap });
      }
      if (t.status === "check_failed") reasons.push("checks");
      if (t.status === "interrupted" || t.status === "failed" || timeout)
        reasons.push("interrupted");
      if (t.status === "needs_review") reasons.push("review");
      if (budgets.length) reasons.push("budget");
      if (!reasons.length) return [];
      for (const reason of reasons) counts[reason]++;
      const failure =
        t.status === "check_failed" && !report?.stale
          ? report?.checks.find((c) => c.status !== "passed")
          : undefined;
      const rejected =
        t.status === "check_failed" &&
        !report?.stale &&
        report?.review?.startsWith("rejected · ");
      const prep = t.preparation;
      const prepFailed =
        t.status === "failed" &&
        prep &&
        prep.status !== "passed" &&
        (!run ||
          run.error === "PREPARATION_FAILED" ||
          prep.at >= (run.end ?? run.at));
      return [
        {
          id: t.id,
          version: t.version,
          reasons,
          budgets,
          timeout,
          retryLimit,
          autoLimit,
          approval: requests[0]
            ? {
                id: requests[0].id,
                summary: clean(requests[0].summary).slice(0, 300),
                count: requests.length,
              }
            : undefined,
          reportId: report?.id,
          failure: failure
            ? {
                id: failure.id,
                program: failure.spec.program,
                args: failure.spec.args,
                status: failure.status,
                exitCode: failure.exitCode,
                excerpt: excerpt(failure.output),
              }
            : undefined,
          feedback: rejected
            ? excerpt(report!.review!.split(" · ").slice(2).join(" · "))
            : undefined,
          preparation: prepFailed ? prep.status : undefined,
          error: prepFailed ? undefined : run?.error,
        },
      ];
    })
    .sort((a, b) => order.indexOf(a.reasons[0]) - order.indexOf(b.reasons[0]));
  return {
    cards,
    counts,
    running,
    today: {
      day: date.day,
      ...totals(today),
      estimated: today.some(
        (e) => e.paid === undefined && effective(e) !== null,
      ),
    },
  };
}
