import { Worker } from "node:worker_threads";
import {
  location,
  owner,
  type scanUsageLogs,
} from "../../core/src/usage-logs.ts";
import type { Entry } from "../../core/src/cost.ts";
import type { Task } from "../../core/src/index.ts";

type Scan = Awaited<ReturnType<typeof scanUsageLogs>>;
let scanner: Worker | undefined,
  pending: Promise<void> | undefined,
  updated = 0;
let snapshot: Scan = { rows: [], bad: 0, files: 0 };
export async function localLogs(force: boolean) {
  if (!pending && (force || Date.now() - updated > 60000)) {
    scanner ??= new Worker(new URL("./log-worker.ts", import.meta.url));
    const worker = scanner;
    pending = new Promise<void>((resolve) => {
      const fail = () => {
        scanner = undefined;
        done({ rows: [], bad: 1, files: 0 });
      };
      const done = (result: Scan) => {
        worker.off("error", fail);
        worker.off("exit", fail);
        worker.off("message", done);
        snapshot = result;
        updated = Date.now();
        pending = undefined;
        resolve();
      };
      worker.once("error", fail);
      worker.once("exit", fail);
      worker.once("message", done);
      worker.postMessage("scan");
    });
  }
  if (pending)
    await Promise.race([pending, new Promise((r) => setTimeout(r, 500))]);
  return { snapshot, scanning: !!pending };
}

export function combined(
  scan: Scan,
  ledger: Entry[],
  tasks: Task[],
  projects: { id: string; root: string }[],
  ordered = true,
) {
  const owned = new Set<string>(),
    trees = new Map<string, string>();
  const accounted = new Set(ledger.filter((e) => e.units).map((e) => e.runId));
  for (const task of tasks) {
    if (task.worktree) trees.set(location(task.worktree), task.projectId);
    for (const run of task.runs)
      if (run.session && accounted.has(run.id))
        owned.add(owner(task.agent, run.session));
  }
  // The ledger survives chat deletion.
  for (const e of ledger) {
    if (!e.units) continue;
    const prefix = e.agent + "/" + e.projectId + "/";
    if (e.id.startsWith(prefix))
      owned.add(owner(e.agent, e.id.slice(prefix.length).split("/")[0]));
  }
  const roots = new Map(projects.map((p) => [location(p.root), p.id]));
  const extra = scan.rows
    .filter((r) => !owned.has(r.session))
    .map((r) => ({
      id: r.id,
      at: r.at,
      agent: r.agent,
      model: r.model,
      runId: r.runId,
      units: r.units,
      estimate: null,
      taskId: "log-" + r.session,
      projectId:
        trees.get(r.folder) ?? roots.get(r.folder) ?? "log-" + r.folder,
      projectLabel: r.projectLabel,
      external: true,
      provider: "external",
      repair: false,
    }));
  const entries = [...ledger, ...extra];
  if (ordered) entries.sort((a, b) => a.at.localeCompare(b.at));
  return {
    entries,
    logs: {
      files: scan.files,
      bad: scan.bad,
      added: extra.length,
      excluded: scan.rows.length - extra.length,
    },
  };
}
