import { parseSchedulePolicy, type SchedulePolicy } from "../../core/src/schedule.ts";
import { parentPort, workerData } from "node:worker_threads";
import {
  mkdirSync,
  existsSync,
  writeFileSync,
  mkdtempSync,
  lstatSync,
} from "node:fs";
import { rm } from "node:fs/promises";
import { join } from "node:path";
import { randomUUID as uuid } from "node:crypto";
import { fileURLToPath } from "node:url";
import {
  inspectTree,
  managedPath,
  removeTree,
} from "../../core/src/worktree.ts";
import {
  beginPreparation,
  endPreparation,
  prepare,
} from "../../core/src/prepare.ts";
import { usageRecords, usageSummary } from "../../core/src/usage-view.ts";
import { combined, localLogs } from "./usage-source.ts";
import { inbox } from "../../core/src/inbox.ts";
import { Store, now } from "./index.ts";
import { execute, clean } from "../../adapters/src/index.ts";
import {
  project,
  projectRefs,
  createTree,
  within,
  canonical,
  verify,
  snapshot,
  ensure,
  git,
  gitAvailable,
  hash,
} from "../../core/src/git.ts";
import {
  type Task,
  type RunOptions,
  reasoningEfforts,
  type Status,
  busy,
  check,
  definitions,
  projectChecks,
  criteria,
  type Spec,
} from "../../core/src/index.ts";
import {
  codex,
  probe,
  chooseBinary,
  type AgentHooks,
} from "../../adapters/src/codex.ts";
import { claude, endpoint } from "../../adapters/src/claude.ts";
import {
  settings,
  runGateway,
  validModel,
  validResponseId,
} from "../../adapters/src/provider.ts";
type Provider = {
  catalogId?: string;
  options?: Record<string, string>;
  id: string;
  version: number;
  name: string;
  base: string;
  model: string;
  models?: string[];
  protocol: string;
  protocols?: string[];
};
const providers = () => store.list<Provider>("providers");
function protocolsOf(provider: Provider) {
  return provider.protocols ?? [provider.protocol];
}
function supportsAgent(provider: Provider, agent: string) {
  return protocolsOf(provider).includes(
    agent === "codex" ? "responses" : "anthropic",
  );
}
function taskProvider(t: Task): Provider | undefined {
  if (!t.provider || !t.providerVersion) return;
  const current = providers().find((p) => p.id === t.provider);
  if (current?.version === t.providerVersion) return current;
  const archived = store.one(
    "SELECT doc FROM provider_versions WHERE provider_id=? AND version=?",
    t.provider,
    t.providerVersion,
  );
  return archived ? JSON.parse(String(archived.doc)) : undefined;
}
import { catalog } from "./catalog.ts";
import {
  empty,
  budget,
  valid,
  record,
  reconcile,
  totals,
  summarizeRuns,
  delta,
  normalize,
  type Ledger,
  type Limits,
  type Price,
} from "../../core/src/cost.ts";
import {
  repairBlock,
  reviewItems,
  repairMessage,
  markdown,
} from "../../core/src/review.ts";
const demo = workerData.demo === true;
mkdirSync(workerData.dir, { recursive: true });
const dir = canonical(workerData.dir);
const store = new Store(join(dir, "workspace.sqlite"));
type Project = Awaited<ReturnType<typeof project>> & {
  preparation?: Spec[];
  checks?: Spec[];
  criteria?: string[];
  defaults?: string[];
  id: string;
  version: number;
  demo: boolean;
};
const projects = () => store.list<Project>("projects"),
  tasks = () => store.list<Task>("tasks");
const config = () =>
  store
    .list<{
      id: string;
      ledger: Ledger;
      days: Record<string, number>;
      month?: number;
    }>("settings")
    .find((x) => x.id === "cost") ?? {
    id: "cost",
    ledger: empty(),
    days: {} as Record<string, number>,
    month: undefined,
  };
function balance(t: Task, c = config()) {
  return budget(
    c.ledger,
    t.id,
    t.projectId,
    { ...t.limits, day: c.days[t.projectId], month: c.month },
    now(),
  );
}
function runRoute(t: Task) {
  const { provider, providerVersion, model } = t;
  return { provider, providerVersion, model: model ?? taskProvider(t)?.model };
}
function resumeSession(t: Task) {
  // An agent thread belongs to one continuous channel revision, even after A → B → A.
  for (let i = t.runs.length - 1; i >= 0; i--) {
    const { route, session } = t.runs[i]!;
    if (
      route &&
      (route.provider !== t.provider ||
        route.providerVersion !== t.providerVersion)
    )
      break;
    if (session) return session;
  }
}
type TakeReceipt = Awaited<ReturnType<typeof runGateway>>["takeReceipt"];
const receiptHash = (provider: string, version: number, id: string) =>
  hash(JSON.stringify([provider, version, id]));
function cost(
  t: Task,
  runId: string,
  key: string,
  raw: Record<string, number>,
  takeReceipt?: TakeReceipt,
) {
  const c = config();
  const run = t.runs.find((x) => x.id === runId)!;
  const route = run.route ?? runRoute(t);
  const codex = t.agent === "codex";
  const cumulative = normalize(raw, codex);
  const scope = [t.agent, t.projectId, run.session ?? runId].join("/");
  const units =
    codex && cumulative
      ? delta(
          c.ledger,
          scope,
          cumulative,
          t.runs.some((r) => r.id !== runId && r.session === run.session),
        )
      : cumulative;
  const entryId =
    scope + "/" + key + (codex ? "/" + hash(JSON.stringify(raw)) : "");
  if (!units || Object.values(units).some(Boolean) || demo) {
    const receipt = units
      ? takeReceipt?.(units.input + units.read + units.write, units.output)
      : undefined;
    const requestHash =
      receipt?.responseId && route.provider && route.providerVersion
        ? receiptHash(route.provider, route.providerVersion, receipt.responseId)
        : undefined;
    record(c.ledger, {
      id: entryId,
      runId,
      at: now(),
      projectId: t.projectId,
      taskId: t.id,
      units,
      agent: t.agent,
      provider: route.provider ?? "default",
      model: route.model ?? "default",
      price: run.price,
      providerVersion: route.providerVersion,
      requestHash,
      paid: receipt?.micros,
      repair: run.repair,
      cli: demo ? (run.repair ? 50000 : 800000) : undefined,
    });
  }
  const status = balance(t, c);
  store.save("settings", c);
  if (status.alerts.length) {
    (t.notices ??= []).push(...status.alerts);
    store.event(t, runId, "budget.alert", status);
  }
  return status.blocked;
}
type CliSettings = { id: string; file: string; version: number };
const cliSettings = () =>
  store
    .list<CliSettings>("settings")
    .filter((x) => x.id === "codex" || x.id === "claude");
for (const cli of cliSettings()) {
  try {
    chooseBinary(cli.id, cli.file);
  } catch {
    /* The executable may have moved. */
  }
}
const active = new Map<string, AbortController>();
// Evaluate the same committed ledger for every affected run. Abort only after
// commit: abort handlers can synchronously expire approvals in a transaction.
function enforceBudgets() {
  const c = config();
  const stops: AbortController[] = [];
  store.transaction(() => {
    for (const t of tasks()) {
      if (!["queued", "running", "waiting_approval"].includes(t.status))
        continue;
      if (!balance(t, c).blocked) continue;
      if (t.status === "queued") {
        t.status = "budget_blocked";
        Object.assign(t.runs.at(-1)!, { end: now(), status: t.status });
        save(t, "budget.blocked");
      } else {
        const controller = active.get(t.id);
        if (!controller || controller.signal.aborted) continue;
        t.status = "stopping";
        save(t, "budget.stopping");
        stops.push(controller);
      }
    }
  });
  for (const controller of stops) controller.abort("budget");
}
const task = (id: string) => {
  const t = tasks().find((t) => t.id === id);
  ensure(t, "TASK_NOT_FOUND");
  return t;
};
const cleaning = new Set<string>();
function treeProject(t: Task) {
  ensure(t.mode !== "chat", "PROJECT_REQUIRED");
  ensure(!t.cleanedAt, "WORKTREE_CLEANED");
  ensure(!cleaning.has(t.id), "TASK_BUSY");
  const p = projects().find((p) => p.id === t.projectId);
  ensure(p, "PROJECT_NOT_FOUND");
  return p;
}
function save(t: Task, type: string, payload: unknown = {}) {
  t.version++;
  store.save("tasks", t);
  store.event(t, t.runs.at(-1)?.id ?? null, type, {
    status: t.status,
    version: t.version,
    ...(payload as object),
  });
}
function change(t: Task, status: Status, type: string, payload: unknown = {}) {
  t.status = status;
  store.transaction(() => save(t, type, payload));
}
function recoverChecks(t: Task) {
  if (!t.pendingReport) return;
  t.reports.push(t.pendingReport);
  delete t.pendingReport;
}
for (const t of tasks())
  if (busy(t.status)) {
    recoverChecks(t);
    for (const a of t.approvals ?? []) a.decision ??= "expired";
    if (t.preparation?.status === "running")
      endPreparation(t.preparation, "interrupted");
    const r = t.runs.at(-1);
    if (r && !r.end) {
      r.status = "interrupted";
      r.end = now();
    }
    change(t, "interrupted", "run.interrupted");
  }
// Git cannot participate in SQLite transactions. Recover completed removals
// only when both directories are gone. Never retry a destructive operation.
type CleanupIntent = {
  id: string;
  taskId: string;
  version: number;
  command: string;
  digest: string;
  at: string;
};
function finishCleanup(t: Task, intent: CleanupIntent) {
  t.cleanedAt = intent.at;
  save(t, "worktree.cleaned");
  store.run("DELETE FROM settings WHERE id=?", intent.id);
  return { id: t.id, version: t.version, cleanedAt: t.cleanedAt };
}
function absent(path: string) {
  try {
    return !lstatSync(path, { throwIfNoEntry: false });
  } catch {
    return false;
  }
}
for (const intent of store
  .list<CleanupIntent>("settings")
  .filter((s) => s.id.startsWith("cleanup/"))) {
  const t = tasks().find((t) => t.id === intent.taskId);
  store.transaction(() => {
    if (
      t &&
      t.archived &&
      !t.cleanedAt &&
      t.version === intent.version &&
      absent(t.worktree) &&
      absent(join(t.common, "worktrees", t.id))
    ) {
      const result = finishCleanup(t, intent);
      store.run(
        "INSERT INTO commands VALUES(?,?,?)",
        intent.command,
        intent.digest,
        JSON.stringify(result),
      );
    } else store.run("DELETE FROM settings WHERE id=?", intent.id);
  });
}
const demoRoot = join(dir, "示例 项目");
async function makeDemo() {
  ensure(demo, "DEMO_ONLY");
  if (!existsSync(demoRoot)) {
    mkdirSync(demoRoot);
    await git(demoRoot, "init", "-b", "main");
    writeFileSync(join(demoRoot, "README.md"), "# Offline demo\n");
    await git(demoRoot, "add", "README.md");
    await git(
      demoRoot,
      "-c",
      "user.name=Demo",
      "-c",
      "user.email=demo@example.invalid",
      "-c",
      "commit.gpgsign=false",
      "commit",
      "-m",
      "Initial",
    );
  }
  return demoRoot;
}
function log(id: string, runId: string, text: string) {
  const t = task(id);
  if (t.runs.at(-1)?.id !== runId || t.runs.at(-1)?.end) return;
  const message = clean(text).slice(0, 8000);
  t.log.push(message);
  t.log = t.log.slice(-100);
  store.transaction(() => {
    store.save("tasks", t);
    store.event(t, runId, "run.output", { text: message });
  });
}
const decisions = new Map<string, (ok: boolean) => void>();
function ask(
  id: string,
  runId: string,
  native: string,
  summary: string,
  signal: AbortSignal,
) {
  const t = task(id);
  if (signal.aborted || t.runs.at(-1)?.id !== runId)
    return Promise.resolve(false);
  const a = {
    id: uuid(),
    native,
    runId,
    summary,
    expires: Date.now() + 120000,
  };
  (t.approvals ??= []).push(a);
  change(t, "waiting_approval", "approval.created", a);
  return new Promise<boolean>((resolve) => {
    const expire = () => {
      const current = task(id);
      const item = current.approvals?.find((x) => x.id === a.id);
      if (!item || item.decision) return;
      item.decision = "expired";
      change(
        current,
        current.status === "stopping"
          ? "stopping"
          : current.approvals?.some((x) => !x.decision)
            ? "waiting_approval"
            : "running",
        "approval.expired",
      );
      decisions.get(a.id)?.(false);
    };
    const timer = setTimeout(expire, 120000);
    signal.addEventListener("abort", expire, { once: true });
    decisions.set(a.id, (ok) => {
      clearTimeout(timer);
      signal.removeEventListener("abort", expire);
      decisions.delete(a.id);
      resolve(ok);
    });
  });
}
function hooks(
  id: string,
  runId: string,
  signal: AbortSignal,
  takeReceipt?: TakeReceipt,
): AgentHooks {
  return {
    text: (s) => {
      if (!signal.aborted) log(id, runId, s);
    },
    activity: (phase, name, text, itemId, detail) => {
      const t = task(id);
      if (t.runs.at(-1)?.id !== runId || t.runs.at(-1)?.end || signal.aborted)
        return;
      store.event(t, runId, "run.activity", {
        phase,
        name: clean(name).slice(0, 96),
        itemId:
          typeof itemId === "string" ? clean(itemId).slice(0, 128) : undefined,
        text: text ? clean(text).slice(0, 8000) : undefined,
        ...detail,
      });
    },
    approve: (native, summary) => ask(id, runId, native, summary, signal),
    session: (session) => {
      const t = task(id),
        r = t.runs.at(-1)!;
      if (r.id !== runId || r.end || signal.aborted) return;
      r.session = session;
      change(t, t.status, "session.started", { session });
    },
    usage: (key, data) => {
      const t = task(id),
        r = t.runs.find((x) => x.id === runId)!;
      const raw = Object.fromEntries(
        Object.entries(data).filter(
          ([, v]) => Number.isSafeInteger(v) && v >= 0,
        ),
      );
      (r.usage ??= []).push({ key, raw });
      const blocked = store.transaction(() => {
        const exceeded = cost(t, runId, key, raw, takeReceipt);
        store.save("tasks", t);
        store.event(t, runId, "usage.raw", { key, raw });
        return exceeded;
      });
      if (blocked) enforceBudgets();
    },
  };
}
function approvedPreparation(t: Task, value: unknown) {
  const p = treeProject(t);
  const approval = value as Body;
  ensure(
    !demo &&
      approval &&
      approval.confirmed === true &&
      Object.keys(approval).every((k) =>
        ["confirmed", "projectVersion", "ids"].includes(k),
      ),
    "CONFIRM_PREPARATION",
  );
  ensure(p.version === approval.projectVersion, "STALE_VERSION");
  ensure(
    p.preparation?.length &&
      JSON.stringify(approval.ids) ===
        JSON.stringify(p.preparation.map((s) => s.id)),
    "CONFIRM_PREPARATION",
  );
  return p.preparation;
}
async function performPreparation(t: Task, signal: AbortSignal) {
  const plan = t.preparation!;
  const p = treeProject(t);
  await prepare(dir, p, t, plan, signal, () => {
    const current = task(t.id);
    if (current.preparation?.id !== plan.id || signal.aborted) return;
    plan.revision++;
    current.preparation = plan;
    store.transaction(() => {
      store.save("tasks", current);
      store.event(current, plan.runId ?? null, "preparation.progress", {
        id: plan.id,
        revision: plan.revision,
      });
    });
  });
  const current = task(t.id);
  ensure(current.preparation?.id === plan.id, "STALE_VERSION");
  current.preparation = plan;
  if (!plan.runId)
    current.status =
      plan.status === "passed"
        ? "draft"
        : plan.status === "cancelled"
          ? "cancelled"
          : "failed";
  store.transaction(() => {
    current.version++;
    store.save("tasks", current);
    store.event(current, plan.runId ?? null, "preparation.finished", {
      id: plan.id,
      status: plan.status,
      version: current.version,
    });
  });
  return current;
}
async function work(id: string, signal: AbortSignal, checksOnly: boolean) {
  let t = task(id);
  const run = t.runs.at(-1);
  const chat = t.mode === "chat";
  let scratch: string | undefined;
  async function cleanup() {
    if (!scratch) return;
    try {
      await rm(scratch, {
        recursive: true,
        force: true,
        maxRetries: 3,
        retryDelay: 100,
      });
    } catch {
      store.event(t, run?.id ?? null, "chat.cleanup_failed", {});
    }
    scratch = undefined;
  }
  try {
    if (t.preparation?.status === "running") {
      const standalone = !t.preparation.runId;
      t = await performPreparation(t, signal);
      if (standalone) return;
      signal.throwIfAborted();
      ensure(t.preparation?.status === "passed", "PREPARATION_FAILED");
    }
    if (chat) {
      ensure(
        !demo && !checksOnly && t.provider && t.model,
        "CHAT_PROVIDER_REQUIRED",
      );
      scratch = mkdtempSync(join(dir, "chat-"));
    } else await verify(t);
    if (!checksOnly) signal.throwIfAborted();
    if (!checksOnly && run) {
      let gateway: Awaited<ReturnType<typeof runGateway>> | undefined;
      const h = hooks(id, run.id, signal, (input, output) =>
        gateway?.takeReceipt(input, output),
      );
      let answered = false;
      if (chat) {
        const saveText = h.text;
        h.text = (s) => {
          if (s.trim()) answered = true;
          saveText(s);
        };
        h.approve = async () => false;
      }
      if (!demo) {
        const input = {
          cwd: scratch ?? t.worktree,
          chat,
          message: run.message,
          session: chat ? undefined : resumeSession(t),
          signal,
          ...run.options,
          schedule: run.schedule,
          ...(chat ? { permissionMode: "read-only" as const } : {}),
        };
        const provider = taskProvider(t);
        if (t.provider)
          ensure(
            provider && provider.version === t.providerVersion,
            "CHANNEL_CHANGED",
          );
        const agentProvider = provider
          ? {
              ...provider,
              protocol: t.agent === "codex" ? "responses" : "anthropic",
            }
          : undefined;
        gateway = agentProvider
          ? await runGateway(
              agentProvider,
              agentProvider.options?.auth === "none" &&
                !agentProvider.options.headerNames
                ? ""
                : await requestKey(t, agentProvider, signal),
              signal,
              chat
                ? {
                    model: t.model!,
                    messages: store.chatMessages(t),
                    options: run.options,
                  }
                : undefined,
            )
          : undefined;
        try {
          if (t.agent === "codex")
            await codex(
              { ...input, model: t.model ?? provider?.model, gateway },
              h,
            );
          else
            await claude(
              input,
              h,
              provider && gateway
                ? { ...gateway, model: t.model ?? provider.model }
                : undefined,
            );
        } catch (e) {
          if (!signal.aborted && gateway?.failure) throw Error(gateway.failure);
          throw e;
        } finally {
          gateway?.close();
        }
      } else {
        ensure(
          demo &&
            t.agent === "fixture" &&
            projects().find((p) => p.id === t.projectId)?.root === demoRoot,
          "AGENT_UNAVAILABLE",
        );
        if (
          t.mode !== "copy" ||
          (await h.approve("copy", "写入 messages.md / Write bilingual copy"))
        ) {
          const script = fileURLToPath(
            new URL("../../adapters/src/demo.mjs", import.meta.url),
          );
          const result = await execute(
            t.worktree,
            process.execPath,
            [script, run.repair ? "repair" : t.mode],
            30000,
            signal,
            (s) => log(id, run.id, s),
          );
          signal.throwIfAborted();
          ensure(result.status === "passed", "AGENT_FAILED");
          if (t.mode === "billing")
            h.usage(run.id, {
              input_tokens: 100,
              output_tokens: 20,
              cache_read_input_tokens: 0,
              cache_creation_input_tokens: 0,
            });
        } else h.text("已拒绝写入 · No file written");
      }
      if (chat) await cleanup();
      signal.throwIfAborted();
      t = task(id);
      const current = t.runs.at(-1)!;
      current.end = now();
      if (chat) {
        ensure(answered, "INCOMPLETE");
        current.status = "answered";
        change(t, "answered", "run.finished");
        return;
      }
      current.status = "needs_review";
      change(t, "verifying", "run.finished");
    }
    // Do not execute project checks or schedule automatic edits for an inspection turn.
    const inspectOnly =
      !checksOnly && (run?.options?.permissionMode === "read-only" || run?.schedule?.scope === 0);
    const report = await check(t, dir, signal, inspectOnly, (pending) => {
      // Persist recovery data without invalidating the Stop button between commands.
      const current = task(id);
      current.pendingReport = pending;
      store.transaction(() => store.save("tasks", current));
    });
    t = task(id);
    delete t.pendingReport;
    t.reports.push(report);
    const blocked = repairBlock(t, balance(t).blocked);
    if (blocked && blocked !== "disabled") report.repairStop = blocked;
    if (!inspectOnly && !signal.aborted && !blocked) {
      const id = uuid();
      t.runs.push({
        id,
        route: runRoute(t),
        price: t.price,
        at: now(),
        message: repairMessage(t),
        status: "queued",
        repair: true,
        parent: run?.id,
      });
      change(t, "queued", "repair.queued", { result: report.result });
      return;
    }
    change(
      t,
      signal.reason === "budget"
        ? "budget_blocked"
        : signal.aborted
          ? "cancelled"
          : report.stale || report.result === "failed"
            ? "check_failed"
            : "needs_review",
      "check.finished",
      { result: report.result },
    );
  } catch (e) {
    if (chat) await cleanup();
    t = task(id);
    recoverChecks(t);
    if (t.preparation?.status === "running")
      endPreparation(t.preparation, signal.aborted ? "cancelled" : "failed");
    const status =
      signal.reason === "budget"
        ? "budget_blocked"
        : signal.aborted
          ? "cancelled"
          : "failed";
    const current = t.runs.at(-1);
    if (current && !current.end) {
      if (status === "failed" || signal.reason === "timeout")
        current.error = signal.reason === "timeout" ? "TIMEOUT" : errorCode(e);
      current.status = status;
      current.end = now();
    }
    t.log.push(errorCode(e));
    change(t, status, "run." + status);
  } finally {
    const last = task(id);
    let expired = false;
    for (const a of last.approvals ?? [])
      if (!a.decision) {
        a.decision = "expired";
        expired = true;
        decisions.get(a.id)?.(false);
      }
    if (expired) change(last, last.status, "approval.expired");
    active.delete(id);
    pump();
  }
}
function launch(t: Task, checksOnly = false) {
  const controller = new AbortController();
  active.set(t.id, controller);
  const timer = t.limits?.seconds
    ? setTimeout(() => {
        if (active.get(t.id) !== controller || controller.signal.aborted)
          return;
        const current = task(t.id);
        (current.notices ??= []).push("TIMEOUT");
        change(current, "stopping", "run.timeout");
        controller.abort("timeout");
      }, t.limits.seconds * 1000)
    : undefined;
  void work(t.id, controller.signal, checksOnly).finally(() =>
    clearTimeout(timer),
  );
}
function scheduler(): { id: string; version: number; concurrency: number } {
  const row = store.one("SELECT doc FROM settings WHERE id='scheduler'");
  return row
    ? JSON.parse(String(row.doc))
    : { id: "scheduler", version: 0, concurrency: 2 };
}
function pump() {
  const { concurrency } = scheduler();
  for (const t of tasks()) {
    if (active.size >= concurrency) break;
    if (t.status === "queued") {
      if (balance(t).blocked) {
        Object.assign(t.runs.at(-1)!, { end: now(), status: "budget_blocked" });
        change(t, "budget_blocked", "budget.blocked");
        continue;
      }
      const run = t.runs.at(-1)!;
      run.status = "running";
      if (run.setup) {
        t.preparation = beginPreparation(run.setup, run.id);
        delete run.setup;
      }
      change(t, "running", "run.started");
      launch(t);
    }
  }
}
function errorCode(e: unknown) {
  return e instanceof Error && /^[A-Z_]+$/.test(e.message)
    ? e.message
    : "OPERATION_FAILED";
}
function str(value: unknown, max = 16000) {
  ensure(
    typeof value === "string" &&
      value.trim() &&
      value.length <= max &&
      !value.includes("\0"),
  );
  return value.trim();
}
type Body = Record<string, unknown>;
function switchRoute(t: Task, value: unknown) {
  const route = value as Body;
  ensure(route && typeof route === "object" && !Array.isArray(route));
  const { provider, providerVersion, model } = route;
  ensure(validModel(model), "INVALID_MODEL");
  const changed =
    provider !== t.provider || providerVersion !== t.providerVersion;
  const profile = changed
    ? providers().find((p) => p.id === provider)
    : taskProvider(t);
  ensure(
    profile && supportsAgent(profile, t.agent),
    "CHANNEL_UNAVAILABLE",
  );
  ensure(profile.version === providerVersion, "STALE_VERSION");
  if (changed) ensure(route.confirmChannel === true, "CONFIRM_CHANNEL");
  if (t.price && (changed || model !== t.model))
    ensure(route.confirmPrice === true, "CONFIRM_PRICE");
  // Old databases stored the route only on the task.
  const previous = runRoute(t);
  for (const run of t.runs) run.route ??= previous;
  t.provider = profile.id;
  t.providerVersion = profile.version;
  t.model = model;
}
function runOptions(b: Body, t: Task, repair: boolean): RunOptions | undefined {
  if (b.options === undefined) return;
  ensure(t.agent === "codex" && !repair, "UNSUPPORTED_OPTIONS");
  const o = b.options as Body;
  ensure(
    o &&
      typeof o === "object" &&
      !Array.isArray(o) &&
      Object.keys(o).every((k) =>
        [
          "permissionMode",
          "collaborationMode",
          "reasoningEffort",
          "fastMode",
        ].includes(k),
      ),
    "INVALID_OPTIONS",
  );
  const {
    permissionMode = "workspace-write",
    collaborationMode = "default",
    reasoningEffort,
    fastMode = false,
  } = o;
  ensure(
    permissionMode === "read-only" ||
      permissionMode === "workspace-write" ||
      permissionMode === "auto-review" ||
      permissionMode === "full-access",
    "INVALID_PERMISSION_MODE",
  );
  ensure(
    collaborationMode === "default" || collaborationMode === "plan",
    "INVALID_COLLABORATION_MODE",
  );
  ensure(
    reasoningEffort === undefined ||
      reasoningEfforts.some((value) => value === reasoningEffort),
    "INVALID_EFFORT",
  );
  ensure(typeof fastMode === "boolean", "INVALID_FAST_MODE");
  ensure(
    permissionMode !== "full-access" || b.confirmFullAccess === true,
    "CONFIRM_FULL_ACCESS",
  );
  ensure(
    collaborationMode !== "plan" || permissionMode === "read-only",
    "PLAN_REQUIRES_READ_ONLY",
  );
  return {
    permissionMode,
    collaborationMode,
    reasoningEffort: reasoningEffort as RunOptions["reasoningEffort"],
    fastMode,
  };
}
async function route(path: string, method: string, b: Body) {
  const [kind, id, action, extra] = path.split("/");
  ensure(extra === undefined, "NOT_FOUND");
  if (method === "GET") {
    if (path === "health")
      return {
        protocol: 1,
        ready: true,
        demo,
        git: gitAvailable,
        scheduler: scheduler(),
      };
    if (path === "events") return { events: store.events(Number(b.after)) };
    if (path === "agents")
      return {
        paths: cliSettings(),
        agents: demo
          ? [{ id: "fixture", available: true }]
          : await Promise.all(["codex", "claude"].map((id) => probe(id, dir))),
      };
    if (path === "usage") {
      const scan =
        !demo && b.logs === "1" ? await localLogs(b.rescan === "1") : undefined;
      const costs = config();
      const merged = scan
        ? combined(
            scan.snapshot,
            costs.ledger.entries,
            tasks(),
            projects(),
            b.view !== "summary",
          )
        : undefined;
      const logs = merged
        ? { logs: { ...merged.logs, scanning: scan?.scanning } }
        : {};
      const entries = merged?.entries ?? costs.ledger.entries;
      if (b.view === "summary") return { ...logs, ...usageSummary(entries) };
      const target = b.taskId
        ? tasks().find((t) => t.id === b.taskId)
        : undefined;
      const rows = entries.filter(
        (e) =>
          ["agent", "projectId", "taskId", "provider", "model", "runId"].every(
            (k) => !b[k] || e[k as keyof typeof e] === b[k],
          ) &&
          (!b.from || e.at >= String(b.from)) &&
          (!b.to || e.at < String(b.to)),
      );
      if (b.view === "records" || b.view === "export")
        return { ...logs, ...usageRecords(rows, b) };
      return {
        rows,
        ...logs,
        ...totals(rows),
        soft: true,
        billing: "not_connected",
        ...(target
          ? {
              sharedLimits: {
                day: costs.days[target.projectId],
                month: costs.month,
              },
            }
          : {}),
      };
    }
    if (path === "providers") return { providers: providers() };
    if (path === "catalog") return catalog(dir, store);
    if (
      kind === "tasks" &&
      ["terminal", "worktree", "cleanup"].includes(action)
    ) {
      const t = task(id),
        p = treeProject(t);
      if (action === "cleanup") {
        const risks: string[] = [];
        if (!t.archived) risks.push("ARCHIVE_REQUIRED");
        if (busy(t.status) || active.has(id)) risks.push("TASK_BUSY");
        const info = {
          worktree: t.worktree,
          version: t.version,
          taskBranch: t.branch,
          risks,
        };
        if (risks.length) return info;
        try {
          const state = await inspectTree(dir, p, t);
          if (task(id).version !== t.version || cleaning.has(id))
            risks.push("STALE_VERSION");
          return { ...info, ...state, risks: [...risks, ...state.risks] };
        } catch (e) {
          return { ...info, risks: [errorCode(e)] };
        }
      }
      const worktree = await managedPath(dir, p, t);
      treeProject(task(id));
      return { worktree, active: busy(t.status) };
    }
    if (path === "projects") return { projects: projects() };
    if (kind === "projects" && id && action === "refs") {
      const saved = projects().find((p) => p.id === id);
      ensure(saved, "PROJECT_NOT_FOUND");
      const { info, branches } = await projectRefs(saved);
      return { project: { ...saved, ...info }, branches };
    }
    if (path === "tasks") {
      const list = tasks(),
        costs = config();
      const conversationPageSize = Number(b.conversationPageSize ?? 256);
      ensure(
        Number.isSafeInteger(conversationPageSize) &&
          conversationPageSize >= 1 &&
          conversationPageSize <= 256,
        "BAD_CURSOR",
      );
      const selected =
        b.conversation === "first"
          ? list[0]
          : list.find((t) => t.id === b.conversation);
      return {
        tasks: list,
        inbox: inbox(list, costs, now()),
        lastEventSeq: store.last(),
        ...(selected
          ? {
              runUsage: summarizeRuns(
                costs.ledger.entries.filter(
                  (row) => row.taskId === selected.id,
                ),
              ),
              conversation: store.conversation(
                selected.id,
                Number.MAX_SAFE_INTEGER,
                conversationPageSize,
              ),
            }
          : {}),
      };
    }
    if (path === "inbox") {
      const list = tasks();
      const summary = inbox(list, config(), now());
      const byId = new Map(list.map((t) => [t.id, t]));
      return {
        ...summary,
        items: summary.cards.map((c) => byId.get(c.id)),
        lastEventSeq: store.last(),
      };
    }
    if (kind === "tasks" && id) {
      const t = task(id);
      if (!action) return { task: t, lastEventSeq: store.last() };
      if (action === "provider") {
        const provider = taskProvider(t);
        ensure(provider, "PROVIDER_NOT_FOUND");
        return {
          provider: {
            ...provider,
            protocol: t.agent === "codex" ? "responses" : "anthropic",
          },
        };
      }
      if (action === "conversation") {
        const before = Number(b.before ?? Number.MAX_SAFE_INTEGER);
        ensure(Number.isSafeInteger(before) && before > 0, "BAD_CURSOR");
        const pageSize = Number(b.pageSize ?? 256);
        ensure(Number.isSafeInteger(pageSize) && pageSize >= 1 && pageSize <= 256, "BAD_CURSOR");
        return store.conversation(t.id, before, pageSize);
      }
      if (["diff", "report", "export"].includes(action))
        ensure(t.mode !== "chat", "PROJECT_REQUIRED");
      if (action === "diff") {
        treeProject(t);
        const limit = Number(b.limit ?? 128000);
        ensure(Number.isSafeInteger(limit) && limit >= 128000 &&
          limit <= 2048000 && limit % 128000 === 0, "BAD_CURSOR");
        if (limit > 128000) ensure(typeof b.snapshotId === "string", "BAD_CURSOR");
        const current = await snapshot(t, t.specs, limit);
        ensure(b.snapshotId === undefined || current.snapshotId === b.snapshotId, "STALE_VERSION");
        return current;
      }
      if (action === "report" || action === "export") {
        const r = t.reports.at(-1);
        ensure(r, "REPORT_NOT_FOUND");
        if (!busy(t.status) && !r.stale && !t.cleanedAt && !cleaning.has(id)) {
          const current = await snapshot(t, t.specs);
          if (
            current.snapshotId !== r.snapshotId &&
            !cleaning.has(id) &&
            task(id).version === t.version
          ) {
            r.stale = true;
            change(t, "check_failed", "report.stale");
          }
        }
        return {
          task: t,
          reports: t.reports,
          markdown: markdown(t, r, config().ledger.entries),
        };
      }
    }
    throw Error("NOT_FOUND");
  }
  const command = str(b.commandId, 100),
    digest = hash(JSON.stringify([method, path, b]));
  const prior = store.one(
    "SELECT digest,result FROM commands WHERE id=?",
    command,
  );
  if (prior) {
    ensure(prior.digest === digest, "COMMAND_CONFLICT");
    return JSON.parse(String(prior.result));
  }
  function commit<R>(f: () => R) {
    return store.transaction(() => {
      const result = f();
      store.run(
        "INSERT INTO commands VALUES(?,?,?)",
        command,
        digest,
        JSON.stringify(result),
      );
      return result;
    });
  }
  if (path === "usage/reconcile" && method === "POST") {
    const { provider, providerVersion, responseId, billLineId, micros } = b;
    ensure(
      b.confirmed === true &&
        b.currency === "USD" &&
        valid(micros) &&
        typeof provider === "string" &&
        valid(providerVersion) &&
        providerVersion > 0 &&
        validResponseId(responseId) &&
        validResponseId(billLineId) &&
        valid(b.inputTokens) &&
        valid(b.outputTokens),
      "INVALID_BILL",
    );
    const c = config();
    const request = receiptHash(provider, providerVersion, responseId);
    const line = receiptHash(provider, providerVersion, billLineId);
    // A duplicated upstream ID is ambiguous even if the caller supplies a run.
    const matches = c.ledger.entries.filter((e) => e.requestHash === request);
    const row = matches[0];
    ensure(
      matches.length === 1 &&
        row.provider === provider &&
        row.providerVersion === providerVersion &&
        row.runId === b.runId &&
        row.taskId === b.taskId &&
        row.units &&
        row.units.input + row.units.read + row.units.write === b.inputTokens &&
        row.units.output === b.outputTokens,
      "UNKNOWN_BILL",
    );
    const t = task(row.taskId);
    ensure(t.version === b.version, "STALE_VERSION");
    ensure(
      t.runs.some((run) => run.id === row.runId),
      "UNKNOWN_BILL",
    );
    ensure(
      (!row.billHash || row.billHash === line) &&
        !c.ledger.entries.some((e) => e !== row && e.billHash === line),
      "BILL_CONFLICT",
    );
    const result = commit(() => {
      reconcile(c.ledger, row.id, micros);
      if (!row.billHash) {
        row.billHash = line;
        row.reconciledAt = now();
        const status = balance(t, c);
        store.save("settings", c);
        if (status.alerts.length) {
          (t.notices ??= []).push(...status.alerts);
          store.save("tasks", t);
          store.event(t, row.runId, "budget.alert", status);
        }
        store.event(t, row.runId, "usage.reconciled", {
          requestHash: request,
          paid: micros,
          estimate: row.estimate,
        });
      }
      return {
        paid: micros,
        estimate: row.estimate,
        reconciledAt: row.reconciledAt,
        difference: row.estimate === null ? null : micros - row.estimate,
      };
    });
    enforceBudgets();
    return result;
  }
  // Archive conservatively. Never remove a Git tree or its evidence.
  if (path === "schedules/retain" && method === "POST") {
    const latest = task(str(b.taskId));
    const policy = latest.runs[0]?.schedule;
    ensure(policy && policy.keep > 0 && Array.isArray(b.protected) &&
      b.protected.every(x => typeof x === "string"), "INVALID_SCHEDULE");
    const protectedIds = new Set(b.protected);
    const candidates = tasks().filter(t => t.projectId === latest.projectId &&
      t.runs[0]?.schedule?.id === policy.id && t.runs.length === 1 && !t.archived &&
      !protectedIds.has(t.id) && !t.notices?.length && !active.has(t.id) &&
      ["accepted","cancelled","failed"].includes(t.status) && !t.pendingReport &&
      !t.approvals?.some(a=>!a.decision)).sort((a,b)=>b.runs[0]!.at.localeCompare(a.runs[0]!.at));
    const safe: Task[] = [];
    for (const t of candidates) {
      try {
        if (!(await inspectTree(dir,treeProject(t),t)).risks.length) safe.push(t);
      } catch { /* Keep unverified worktrees. */ }
    }
    return commit(() => {
      let archived=0;
      for (const t of safe.slice(policy.keep)) {
        if (task(t.id).version !== t.version || active.has(t.id) || cleaning.has(t.id)) continue;
        t.archived = true;
        save(t,"schedule.archived");
        archived++;
      }
      return {archived};
    });
  }
  if (kind === "tasks" && action === "budget" && method === "PUT") {
    const t = task(id);
    ensure(t.version === b.version, "STALE_VERSION");
    const c = config();
    const limits: Limits = { ...t.limits };
    if (b.price) {
      const price = b.price as Price;
      ensure(
        price.rates &&
          Object.entries(price.rates).every(
            ([k, v]) =>
              ["input", "read", "write", "output"].includes(k) && valid(v),
          ),
      );
      t.price = { id: uuid(), rates: price.rates };
    }
    for (const k of ["day", "month", "task", "seconds", "retries"] as const) {
      const v = b[k];
      if (v === undefined) continue;
      ensure(valid(v) && v > 0);
      if (k === "seconds" || k === "retries") {
        ensure(v <= 86400);
        limits[k] = v;
        continue;
      }
      ensure(
        demo ||
          (t.price &&
            (["input", "read", "write", "output"] as const).every((key) =>
              valid(t.price!.rates[key]),
            )),
        "PRICE_REQUIRED",
      );
      if (k === "day") c.days[t.projectId] = v;
      else if (k === "month") c.month = v;
      else limits.task = v;
    }
    t.limits = limits;
    // Updating a time limit must not acknowledge a separate budget alert.
    if (b.seconds !== undefined)
      t.notices = t.notices?.filter((n) => n !== "TIMEOUT");
    commit(() => {
      store.save("settings", c);
      save(t, "budget.updated");
      return { task: t };
    });
    enforceBudgets();
    return { task: t };
  }
  if (kind === "agents" && method === "PUT") {
    ensure(
      !demo &&
        ["codex", "claude"].includes(id) &&
        !action &&
        b.confirmed === true,
      "INVALID_CLI",
    );
    const file = canonical(str(b.file, 1024));
    const prior = cliSettings().find((c) => c.id === id);
    ensure(b.version === (prior?.version ?? 0), "STALE_VERSION");
    ensure(
      !projects().some((p) => within(p.root, file)) &&
        !tasks().some((t) => t.mode !== "chat" && within(t.worktree, file)),
      "UNSAFE_PATH",
    );
    chooseBinary(id, file);
    const info = await probe(id, dir);
    ensure(info.available, "INVALID_CLI");
    const current = { id, file, version: (prior?.version ?? 0) + 1 };
    return commit(() => {
      store.save("settings", current);
      return current;
    });
  }
  if (kind === "providers" && method === "PUT") {
    const models = b.models;
    ensure(
      models === undefined ||
        (Array.isArray(models) &&
          models.length <= 500 &&
          models.every(validModel)),
      "INVALID_MODEL",
    );
    const suggestions = models ? { models: [...new Set<string>(models)] } : {};
    const previous = providers().find((p) => p.id === id);
    const protocols = b.protocols === undefined
      ? previous
        ? protocolsOf(previous)
        : [String(b.protocol)]
      : b.protocols;
    ensure(
      Array.isArray(protocols) &&
        protocols.length >= 1 &&
        protocols.length <= 2 &&
        protocols.every(
          (value) => value === "anthropic" || value === "responses",
        ) &&
        new Set(protocols).size === protocols.length,
      "CHANNEL_UNAVAILABLE",
    );
    // Updating suggestions alone never changes the channel or credential version.
    if (
      previous &&
      !demo &&
      !action &&
      models &&
      Object.keys(b).every((k) =>
        ["commandId", "version", "models"].includes(k),
      )
    ) {
      ensure(previous.version === b.version, "STALE_VERSION");
      const provider = { ...previous, ...suggestions };
      return commit(() => {
        store.save("providers", provider);
        return { provider };
      });
    }
    ensure(
      /^[a-zA-Z0-9_-]{1,64}$/.test(id) &&
        !action &&
        (b.protocol === "anthropic" || b.protocol === "responses") &&
        protocols.includes(b.protocol) &&
        !demo,
    );
    ensure(
      Object.keys(b).every((k) =>
        [
          "commandId",
          "version",
          "name",
          "base",
          "model",
          "models",
          "catalogId",
          "protocol",
          "protocols",
          "options",
        ].includes(k),
      ),
    );
    const model = b.model === undefined ? "" : b.model;
    ensure(model === "" || validModel(model), "INVALID_MODEL");
    ensure((previous?.version ?? 0) === b.version, "STALE_VERSION");
    const base = endpoint(str(b.base, 500));
    // A matching URL alone never links an imported channel to a catalog card.
    const catalogId = previous
      ? previous.base === base
        ? previous.catalogId
        : undefined
      : b.catalogId;
    if (catalogId !== undefined && !previous)
      ensure(
        typeof catalogId === "string" &&
          catalog(dir, store).catalogs.some(
            (card) => card.id === catalogId && card.baseURL === base,
          ),
        "CHANNEL_UNAVAILABLE",
      );
    ensure(b.catalogId === undefined || b.catalogId === catalogId);
    const p = {
      id,
      ...(catalogId ? { catalogId } : {}),
      version: (previous?.version ?? 0) + 1,
      name: str(b.name, 100),
      model,
      ...suggestions,
      protocol: b.protocol,
      protocols,
      base,
      ...(b.options !== undefined
        ? { options: settings(endpoint(str(b.base, 500)), b.options) }
        : {}),
    };
    return commit(() => {
      // A channel edit must never redirect an existing task to a new endpoint.
      if (
        previous &&
        tasks().some(
          (t) => t.provider === id && t.providerVersion === previous.version,
        )
      ) {
        const { models: _suggestions, ...route } = previous;
        store.run(
          "INSERT INTO provider_versions(provider_id,version,doc) VALUES(?,?,?)",
          id,
          previous.version,
          JSON.stringify(route),
        );
      }
      store.save("providers", p);
      return { provider: p };
    });
  }
  ensure(method === "POST", "NOT_FOUND");
  if (path === "scheduler") {
    const current = scheduler();
    ensure(b.version === current.version, "STALE_VERSION");
    ensure(
      valid(b.concurrency) && b.concurrency >= 1 && b.concurrency <= 8,
      "INVALID_CONCURRENCY",
    );
    const updated = {
      ...current,
      version: current.version + 1,
      concurrency: b.concurrency,
    };
    const result = commit(() => {
      store.save("settings", updated);
      return { scheduler: updated };
    });
    // Lower limits affect future starts. Never stop active work on a settings edit.
    pump();
    return result;
  }
  if (path === "projects") {
    ensure(b.trusted === true && b.version === 0, "TRUST_REQUIRED");
    const root = demo ? await makeDemo() : str(b.root);
    const info = await project(root);
    const existing = projects().find((p) => p.root === info.root);
    const p = {
      ...(existing?.common === info.common ? existing : {}),
      ...info,
      id: existing?.id ?? uuid(),
      version: (existing?.version || 0) + 1,
      demo,
    };
    return commit(() => {
      store.save("projects", p);
      return { project: p };
    });
  }
  if (kind === "projects" && action === "preparation") {
    const p = projects().find((x) => x.id === id);
    ensure(!demo && p, "PROJECT_NOT_FOUND");
    ensure(p.version === b.version, "STALE_VERSION");
    ensure(b.confirmed === true, "CONFIRM_PREPARATION");
    const updated = {
      ...p,
      version: p.version + 1,
      preparation: projectChecks(b.steps),
    };
    return commit(() => {
      store.save("projects", updated);
      return { project: updated };
    });
  }
  if (kind === "projects" && action === "checks") {
    const p = projects().find((x) => x.id === id);
    ensure(!demo && p, "PROJECT_NOT_FOUND");
    ensure(p.version === b.version, "STALE_VERSION");
    ensure(b.confirmed === true, "CONFIRM_CHECKS");
    const checks = projectChecks(b.checks);
    const defaults = definitions(b.defaults).map((spec) => spec.id);
    const updated = {
      ...p,
      version: p.version + 1,
      checks,
      defaults,
      criteria: criteria(b.criteria),
    };
    return commit(() => {
      store.save("projects", updated);
      return { project: updated };
    });
  }
  const chat = path === "chats";
  if (chat || (kind === "projects" && action === "tasks")) {
    const p = chat ? undefined : projects().find((x) => x.id === id);
    ensure(chat || p, "PROJECT_NOT_FOUND");
    ensure(b.version === (p?.version ?? 0), "STALE_VERSION");
    if (chat) {
      ensure(!demo && b.provider, "CHAT_PROVIDER_REQUIRED");
      ensure(
        Object.keys(b).every((k) =>
          [
            "commandId",
            "version",
            "goal",
            "agent",
            "provider",
            "providerVersion",
            "model",
          ].includes(k),
        ),
        "PROJECT_REQUIRED",
      );
    }
    const trimmedGoal = str(b.goal),
      goal = !chat && !demo && b.preservePrompt === true ? b.goal as string : trimmedGoal,
      taskId = uuid();
    const mode = chat
      ? "chat"
      : demo
        ? b.mode === "copy"
          ? "copy"
          : "billing"
        : "";
    if (!demo && Array.isArray(b.checkIds) && b.checkIds.length)
      ensure(b.confirmed === true, "CONFIRM_CHECKS");
    const specs = definitions(
      demo ? (mode === "copy" ? [] : ["node-test"]) : (b.checkIds ?? []),
      p?.checks,
    );
    const manual = criteria(b.criteria ?? []);
    const agent = demo ? "fixture" : str(b.agent, 50);
    ensure(demo || ["codex", "claude"].includes(agent), "AGENT_UNAVAILABLE");
    const provider = b.provider
      ? providers().find((p) => p.id === b.provider)
      : undefined;
    if (b.provider)
      ensure(
        provider && supportsAgent(provider, agent),
        "CHANNEL_UNAVAILABLE",
      );
    ensure(
      b.providerVersion === undefined ||
        (provider && b.providerVersion === provider.version),
      "STALE_VERSION",
    );
    const model = b.model === undefined ? provider?.model : b.model;
    ensure(provider ? validModel(model) : model === undefined, "INVALID_MODEL");
    const tree = chat
      ? { worktree: "", common: "", base: "", branch: "" }
      : await createTree(dir, p!, taskId, b.base ? str(b.base) : "HEAD");
    const t: Task = {
      ...tree,
      provider: provider?.id,
      providerVersion: provider?.version,
      model: validModel(model) ? model : undefined,
      id: taskId,
      projectId: chat ? "chat" : id,
      limits: demo && mode === "billing" ? { task: 1000000 } : {},
      goal,
      title: trimmedGoal.slice(0, 50),
      mode,
      agent,
      status: "draft",
      version: 0,
      runs: [],
      specs,
      criteria: manual,
      reports: [],
      archived: false,
      log: [],
    };
    return commit(() => {
      save(t, "task.created");
      return { task: t };
    });
  }
  if (kind === "approvals" && action === "decision") {
    const t = task(str(b.taskId));
    const a = t.approvals?.find((x) => x.id === id);
    const reply = decisions.get(id);
    ensure(
      t.status === "waiting_approval" &&
        a &&
        !a.decision &&
        a.expires > Date.now() &&
        a.native === b.native &&
        a.runId === b.runId &&
        t.runs.at(-1)?.id === a.runId &&
        reply &&
        t.version === b.version,
      "STALE_APPROVAL",
    );
    ensure(b.decision === "allow" || b.decision === "deny");
    a.decision = b.decision;
    t.status = t.approvals!.some((x) => !x.decision)
      ? "waiting_approval"
      : "running";
    const result = commit(() => {
      save(t, "approval.decided", a);
      return { id, version: t.version };
    });
    reply(a.decision === "allow");
    return result;
  }
  if (kind === "runs" && action === "interrupt") {
    const t = task(str(b.taskId));
    ensure(
      t.version === b.version &&
        t.runs.at(-1)?.id === id &&
        busy(t.status) &&
        t.status !== "preparing",
      "STALE_VERSION",
    );
    const queued = t.status === "queued";
    t.status = queued ? "cancelled" : "stopping";
    if (queued) Object.assign(t.runs.at(-1)!, { end: now(), status: t.status });
    const result = commit(() => {
      save(t, "run.interrupt");
      return { task: t };
    });
    active.get(t.id)?.abort();
    return result;
  }
  ensure(kind === "tasks" && id, "NOT_FOUND");
  const t = task(id);
  ensure(t.version === b.version, "STALE_VERSION");
  if (action === "cancel-checks") {
    const controller = active.get(id);
    ensure(
      method === "POST" && t.status === "verifying" && controller,
      "STALE_VERSION",
    );
    t.status = "stopping";
    const result = commit(() => {
      save(t, "check.stopping");
      return { id, version: t.version };
    });
    controller.abort();
    return result;
  }
  if (action === "cancel-preparation") {
    const controller = active.get(id);
    ensure(
      t.status === "preparing" &&
        controller &&
        t.preparation?.id === b.preparationId,
      "STALE_VERSION",
    );
    t.status = "stopping";
    const result = commit(() => {
      save(t, "preparation.stopping");
      return { id, version: t.version };
    });
    controller.abort();
    return result;
  }
  ensure(!busy(t.status), "TASK_BUSY");
  if (action === "cleanup") {
    const p = treeProject(t);
    ensure(
      method === "POST" &&
        b.confirmed === true &&
        typeof b.stamp === "string" &&
        /^[a-f0-9]{64}$/.test(b.stamp) &&
        Object.keys(b).every((k) =>
          ["version", "confirmed", "stamp", "commandId"].includes(k),
        ),
      "CONFIRM_CLEANUP",
    );
    ensure(t.archived, "ARCHIVE_REQUIRED");
    ensure(!active.has(id), "TASK_BUSY");
    cleaning.add(id);
    const intent: CleanupIntent = {
      id: "cleanup/" + id,
      taskId: id,
      version: t.version,
      command,
      digest,
      at: now(),
    };
    try {
      await removeTree(dir, p, t, b.stamp, () => {
        ensure(
          task(id).version === t.version && !active.has(id),
          "STALE_VERSION",
        );
        store.save("settings", intent);
      });
      return commit(() => finishCleanup(t, intent));
    } catch (error) {
      if (!absent(t.worktree))
        store.run("DELETE FROM settings WHERE id=?", intent.id);
      throw error;
    } finally {
      cleaning.delete(id);
    }
  }
  if (
    t.cleanedAt &&
    (action !== "settings" ||
      Object.keys(b).some(
        (k) => !["title", "commandId", "version", "archived"].includes(k),
      ))
  )
    throw Error("WORKTREE_CLEANED");
  if (action === "delete") {
    ensure(
      method === "POST" && t.mode === "chat" && b.confirmed === true,
      "INVALID_DELETE",
    );
    ensure(!active.has(id), "TASK_BUSY");
    return commit(() => {
      store.deleteChat(id);
      return { deleted: id };
    });
  }
  if (t.mode === "chat") {
    ensure(
      !["checks", "review"].includes(action) &&
        !b.repair &&
        b.autoRepair === undefined &&
        b.checkIds === undefined &&
        b.criteria === undefined &&
        !b.confirmFullAccess,
      "PROJECT_REQUIRED",
    );
  }
  if (action === "review") {
    const r = t.reports.at(-1);
    ensure(
      r &&
        (t.status === "needs_review" ||
          (t.status === "check_failed" &&
            r.result === "failed" &&
            !r.review &&
            b.decision === "accepted" &&
            b.waiver !== undefined)) &&
        !["interrupted", "cancelled"].includes(r.result) &&
        r.snapshotId === b.snapshotId &&
        r.id === b.reportId &&
        !r.stale,
      "REPORT_STALE",
    );
    const current = await snapshot(t, t.specs);
    ensure(task(id).version === t.version, "STALE_VERSION");
    if (current.snapshotId !== r.snapshotId) {
      r.stale = true;
      change(t, "check_failed", "report.stale");
      throw Error("REPORT_STALE");
    }
    ensure(b.decision === "accepted" || b.decision === "rejected");
    Object.assign(r, reviewItems(r, b));
    const reason = b.reason === "" ? "" : clean(str(b.reason, 500));
    r.review = b.decision + " · " + now() + (reason ? " · " + reason : "");
    t.status = b.decision === "accepted" ? "accepted" : "check_failed";
    if (b.decision === "accepted") t.notices = [];
    return commit(() => {
      save(t, "review.saved");
      return { task: t };
    });
  }
  if (action === "settings") {
    if (b.title) t.title = str(b.title, 80);
    if (typeof b.archived === "boolean") t.archived = b.archived;
    if (b.checkIds !== undefined || b.criteria !== undefined) {
      ensure(b.confirmed === true);
      const previous = JSON.stringify([t.specs, t.criteria ?? []]);
      if (b.checkIds !== undefined) {
        const p = projects().find((x) => x.id === t.projectId);
        ensure(p, "PROJECT_NOT_FOUND");
        if (
          b.projectVersion !== undefined ||
          (Array.isArray(b.checkIds) &&
            b.checkIds.some(
              (id) => typeof id === "string" && id.startsWith("custom-"),
            ))
        )
          ensure(b.projectVersion === p.version, "STALE_VERSION");
        t.specs = definitions(b.checkIds, p.checks);
      }
      if (b.criteria !== undefined) t.criteria = criteria(b.criteria);
      if (previous !== JSON.stringify([t.specs, t.criteria ?? []])) {
        for (const r of t.reports) r.stale = true;
        if (t.reports.length) t.status = "check_failed";
      }
    }
    if (b.autoRepair !== undefined) {
      ensure(valid(b.autoRepair) && b.autoRepair <= 10, "INVALID_REPAIR_LIMIT");
      t.autoRepair = b.autoRepair;
      if (b.autoRepair) t.repairLimit = b.autoRepair;
    }
    return commit(() => {
      save(t, "task.updated");
      return { task: t };
    });
  }
  if (action === "prepare") {
    ensure(!t.archived, "ARCHIVED");
    ensure(
      Object.keys(b).every((k) =>
        ["version", "commandId", "preparation"].includes(k),
      ),
      "CONFIRM_PREPARATION",
    );
    const specs = approvedPreparation(t, b.preparation);
    ensure(active.size < scheduler().concurrency, "CHECK_CAPACITY");
    t.notices = t.notices?.filter((n) => n !== "TIMEOUT");
    t.preparation = beginPreparation(specs);
    for (const r of t.reports) r.stale = true;
    t.status = "preparing";
    const result = commit(() => {
      save(t, "preparation.started", { preparationId: t.preparation!.id });
      return { id, version: t.version, preparationId: t.preparation!.id };
    });
    launch(t);
    return result;
  }
  if (action === "runs") {
    ensure(!t.archived, "ARCHIVED");
    const repair = b.repair === true;
    ensure(!repair || t.status === "check_failed", "INVALID_REPAIR");
    if (repair && t.limits?.retries)
      ensure(
        t.runs.filter((r) => r.repair).length < t.limits.retries,
        "RETRY_LIMIT",
      );
    if (b.route !== undefined) {
      ensure(!demo && !repair, "CHANNEL_UNAVAILABLE");
      switchRoute(t, b.route);
    }
    const options = runOptions(b, t, repair);
    let schedule: SchedulePolicy | undefined;
    if (b.schedule !== undefined) {
      ensure(!demo && !repair && t.mode !== "chat" && !t.runs.length && t.status === "draft" &&
        !b.preparation && !b.route && !b.message && !t.specs.length, "INVALID_SCHEDULE");
      schedule = parseSchedulePolicy(b.schedule);
      if (t.agent === "codex") {
        ensure(options?.permissionMode === (schedule.scope === 0 ? "read-only" : "workspace-write")
          && options.collaborationMode === "default", "INVALID_SCHEDULE");
      }
      schedule.roots = schedule.roots.map(path => {
        const root = canonical(path);
        ensure(lstatSync(root).isDirectory() && !within(t.worktree,root) &&
          !within(root,t.worktree) && !within(dir,root) && !within(root,dir), "INVALID_ROOT");
        return root;
      });
      if (schedule.seconds) t.limits = {...t.limits, seconds:schedule.seconds};
    }
    const setup =
      b.preparation === undefined
        ? undefined
        : approvedPreparation(t, b.preparation);
    if (setup)
      ensure(
        !repair &&
          !t.runs.length &&
          !t.reports.length &&
          !t.preparation &&
          options?.permissionMode !== "read-only",
        "CONFIRM_PREPARATION",
      );
    if (t.mode === "chat" && options)
      ensure(
        options.permissionMode === "read-only" &&
          options.collaborationMode === "default",
        "PROJECT_REQUIRED",
      );
    const runId = uuid();
    t.runs.push({
      schedule,
      setup,
      options,
      route: runRoute(t),
      price: t.price,
      id: runId,
      at: now(),
      message: repair ? repairMessage(t) : b.message ? str(b.message) : t.goal,
      status: "queued",
      parent: t.runs.at(-1)?.id,
      repair,
    });
    t.status = "queued";
    t.notices = t.notices?.filter((n) => n !== "TIMEOUT");
    const result = commit(() => {
      ensure(!balance(t).blocked, "BUDGET_BLOCKED");
      save(t, "run.queued");
      return { runId, id, version: t.version };
    });
    pump();
    return result;
  }
  if (action === "checks") {
    ensure(
      !Object.keys(b).some(
        (k) => !["version", "commandId", "checkIds"].includes(k),
      ) &&
        (!b.checkIds ||
          JSON.stringify(b.checkIds) ===
            JSON.stringify(t.specs.map((s) => s.id))),
      "UNKNOWN_CHECK",
    );
    ensure(active.size < scheduler().concurrency, "CHECK_CAPACITY");
    t.notices = t.notices?.filter((n) => n !== "TIMEOUT");
    t.status = "verifying";
    const result = commit(() => {
      save(t, "check.started");
      return { id, version: t.version };
    });
    launch(t, true);
    return result;
  }
  throw Error("NOT_FOUND");
}
const secrets = new Map<string, (key: string) => void>();
async function requestKey(t: Task, p: Provider, signal: AbortSignal) {
  signal.throwIfAborted();
  const id = uuid();
  const key = await new Promise<string>((resolve) => {
    const cancel = () => secrets.get(id)?.("");
    const timer = setTimeout(cancel, 30000);
    signal.addEventListener("abort", cancel, { once: true });
    secrets.set(id, (s) => {
      clearTimeout(timer);
      signal.removeEventListener("abort", cancel);
      secrets.delete(id);
      resolve(s);
    });
    parentPort!.postMessage({
      id,
      credential: {
        taskId: t.id,
        runId: t.runs.at(-1)!.id,
        provider: p.id,
        agent: t.agent,
        version: p.version,
        base: p.base,
      },
    });
  });
  ensure(key, "CREDENTIAL_DENIED");
  return key;
}
let writes = Promise.resolve();
parentPort!.on("message", ({ path, body, method, id }) => {
  if (method === "credential") {
    secrets.get(id)?.(body);
    return;
  }
  const respond = async () => {
    try {
      const data = await route(path, method, body);
      parentPort!.postMessage({ id, reply: { status: 200, body: data } });
    } catch (e) {
      const code = errorCode(e);
      parentPort!.postMessage({
        id,
        reply: {
          status: code.endsWith("NOT_FOUND")
            ? 404
            : [
                  "STALE_VERSION",
                  "TASK_BUSY",
                  "COMMAND_CONFLICT",
                  "BILL_CONFLICT",
                  "REPORT_STALE",
                  "BUDGET_BLOCKED",
                ].includes(code)
              ? 409
              : 400,
          body: {
            code,
            message: code,
            retryable: code === "WORKTREE_FAILED",
            requestId: uuid(),
          },
        },
      });
    }
  };
  if (method === "GET") void respond();
  else writes = writes.then(respond);
});
parentPort!.postMessage({ id: "ready" });
