import { parentPort, workerData } from "node:worker_threads";
import { mkdirSync, existsSync, writeFileSync, mkdtempSync } from "node:fs";
import { rm } from "node:fs/promises";
import { join } from "node:path";
import { randomUUID as uuid } from "node:crypto";
import { fileURLToPath } from "node:url";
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
} from "../../adapters/src/provider.ts";
type Provider = {
  options?: Record<string, string>;
  id: string;
  version: number;
  name: string;
  base: string;
  model: string;
  models?: string[];
  protocol: string;
};
const providers = () => store.list<Provider>("providers");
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
  totals,
  summarizeRuns,
  delta,
  normalize,
  type Ledger,
  type Limits,
  type Price,
} from "../../core/src/cost.ts";
import { canRepair, repairMessage, markdown } from "../../core/src/review.ts";
const demo = workerData.demo === true;
mkdirSync(workerData.dir, { recursive: true });
const dir = canonical(workerData.dir);
const store = new Store(join(dir, "workspace.sqlite"));
type Project = Awaited<ReturnType<typeof project>> & {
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
function cost(
  t: Task,
  runId: string,
  key: string,
  raw: Record<string, number>,
  takeBill?: (input: number, output: number) => number | undefined,
) {
  const c = config();
  const run = t.runs.find((x) => x.id === runId)!;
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
  if (!units || Object.values(units).some(Boolean) || demo)
    record(c.ledger, {
      id: entryId,
      runId,
      at: now(),
      projectId: t.projectId,
      taskId: t.id,
      units,
      agent: t.agent,
      provider: t.provider ?? "default",
      model: t.model ?? taskProvider(t)?.model ?? "default",
      price: run.price,
      paid: units
        ? takeBill?.(units.input + units.read + units.write, units.output)
        : undefined,
      repair: run.repair,
      cli: demo ? (run.repair ? 50000 : 800000) : undefined,
    });
  const status = balance(t, c);
  store.save("settings", c);
  if (status.alerts.length) {
    (t.notices ??= []).push(...status.alerts);
    store.event(t, runId, "budget.alert", status);
  }
  if (status.blocked && t.runs.at(-1)?.id === runId && active.has(t.id)) {
    t.status = "stopping";
    queueMicrotask(() => active.get(t.id)?.abort("budget"));
  }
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
const task = (id: string) => {
  const t = tasks().find((t) => t.id === id);
  ensure(t, "TASK_NOT_FOUND");
  return t;
};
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
for (const t of tasks())
  if (busy(t.status)) {
    for (const a of t.approvals ?? []) a.decision ??= "expired";
    const r = t.runs.at(-1);
    if (r && !r.end) {
      r.status = "interrupted";
      r.end = now();
    }
    change(t, "interrupted", "run.interrupted");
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
  if (t.runs.at(-1)?.id !== runId) return;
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
  takeBill?: (input: number, output: number) => number | undefined,
): AgentHooks {
  return {
    text: (s) => log(id, runId, s),
    activity: (phase, name, text, itemId, detail) => {
      const t = task(id);
      if (t.runs.at(-1)?.id !== runId || signal.aborted) return;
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
      ensure(r.id === runId);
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
      store.transaction(() => {
        cost(t, runId, key, raw, takeBill);
        store.save("tasks", t);
        store.event(t, runId, "usage.raw", { key, raw });
      });
    },
  };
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
    if (chat) {
      ensure(
        !demo && !checksOnly && t.provider && t.model,
        "CHAT_PROVIDER_REQUIRED",
      );
      scratch = mkdtempSync(join(dir, "chat-"));
    } else await verify(t);
    signal.throwIfAborted();
    if (!checksOnly && run) {
      let gateway: Awaited<ReturnType<typeof runGateway>> | undefined;
      const h = hooks(id, run.id, signal, (input, output) =>
        gateway?.takeBill(input, output),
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
          session: chat
            ? undefined
            : t.runs.findLast((r) => r.session)?.session,
          signal,
          ...run.options,
          ...(chat ? { permissionMode: "read-only" as const } : {}),
        };
        const provider = taskProvider(t);
        if (t.provider)
          ensure(
            provider && provider.version === t.providerVersion,
            "CHANNEL_CHANGED",
          );
        gateway = provider
          ? await runGateway(
              provider,
              provider.options?.auth === "none" && !provider.options.headerNames
                ? ""
                : await requestKey(t, provider),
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
      !checksOnly && run?.options?.permissionMode === "read-only";
    const report = await check(t, dir, signal, inspectOnly);
    t = task(id);
    t.reports.push(report);
    if (!inspectOnly && !signal.aborted && canRepair(t, balance(t).blocked)) {
      const id = uuid();
      t.runs.push({
        id,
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
    const status =
      signal.reason === "budget"
        ? "budget_blocked"
        : signal.aborted
          ? "cancelled"
          : "failed";
    if (signal.reason === "timeout") (t.notices ??= []).push("TIMEOUT");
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
    ? setTimeout(() => controller.abort("timeout"), t.limits.seconds * 1000)
    : undefined;
  void work(t.id, controller.signal, checksOnly).finally(() =>
    clearTimeout(timer),
  );
}
function pump() {
  for (const t of tasks()) {
    if (active.size >= 2) break;
    if (t.status === "queued") {
      if (balance(t).blocked) {
        change(t, "budget_blocked", "budget.blocked");
        continue;
      }
      t.runs.at(-1)!.status = "running";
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
      return { protocol: 1, ready: true, demo, git: gitAvailable };
    if (path === "events") return { events: store.events(Number(b.after)) };
    if (path === "agents")
      return {
        paths: cliSettings(),
        agents: demo
          ? [{ id: "fixture", available: true }]
          : await Promise.all(["codex", "claude"].map((id) => probe(id, dir))),
      };
    if (path === "usage") {
      const rows = config().ledger.entries.filter(
        (e) =>
          ["agent", "projectId", "taskId", "provider", "model", "runId"].every(
            (k) => !b[k] || e[k as keyof typeof e] === b[k],
          ) &&
          (!b.from || e.at >= String(b.from)) &&
          (!b.to || e.at < String(b.to)),
      );
      return { rows, ...totals(rows), soft: true, billing: "not_connected" };
    }
    if (path === "providers") return { providers: providers() };
    if (path === "catalog") return catalog(dir, store);
    if (kind === "tasks" && action === "terminal") {
      const t = task(id);
      ensure(t.mode !== "chat", "PROJECT_REQUIRED");
      return { worktree: await verify(t), active: busy(t.status) };
    }
    if (path === "projects") return { projects: projects() };
    if (kind === "projects" && id && action === "refs") {
      const saved = projects().find((p) => p.id === id);
      ensure(saved, "PROJECT_NOT_FOUND");
      const { info, branches } = await projectRefs(saved);
      return { project: { ...saved, ...info }, branches };
    }
    if (path === "tasks") {
      const list = tasks();
      const selected =
        b.conversation === "first"
          ? list[0]
          : list.find((t) => t.id === b.conversation);
      return {
        tasks: list,
        lastEventSeq: store.last(),
        ...(selected
          ? {
              runUsage: summarizeRuns(
                config().ledger.entries.filter(
                  (row) => row.taskId === selected.id,
                ),
              ),
              conversation: store.conversation(
                selected.id,
                Number.MAX_SAFE_INTEGER,
              ),
            }
          : {}),
      };
    }
    if (path === "inbox")
      return {
        items: tasks().filter(
          (t) =>
            [
              "check_failed",
              "interrupted",
              "needs_review",
              "waiting_approval",
              "failed",
              "budget_blocked",
            ].includes(t.status) || t.notices?.length,
        ),
      };
    if (kind === "tasks" && id) {
      const t = task(id);
      if (!action) return { task: t, lastEventSeq: store.last() };
      if (action === "provider") {
        const provider = taskProvider(t);
        ensure(provider, "PROVIDER_NOT_FOUND");
        return { provider };
      }
      if (action === "conversation") {
        const before = Number(b.before ?? Number.MAX_SAFE_INTEGER);
        ensure(Number.isSafeInteger(before) && before > 0, "BAD_CURSOR");
        return store.conversation(t.id, before);
      }
      if (["diff", "report", "export"].includes(action))
        ensure(t.mode !== "chat", "PROJECT_REQUIRED");
      if (action === "diff") return snapshot(t, t.specs);
      if (action === "report" || action === "export") {
        const r = t.reports.at(-1);
        ensure(r, "REPORT_NOT_FOUND");
        if (!busy(t.status) && !r.stale) {
          const current = await snapshot(t, t.specs);
          if (
            current.snapshotId !== r.snapshotId &&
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
      ensure(demo || t.price, "PRICE_REQUIRED");
      if (k === "day") c.days[t.projectId] = v;
      else if (k === "month") c.month = v;
      else limits.task = v;
    }
    t.limits = limits;
    t.notices = [];
    return commit(() => {
      store.save("settings", c);
      save(t, "budget.updated");
      return { task: t };
    });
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
          "protocol",
          "options",
        ].includes(k),
      ),
    );
    const model = b.model === undefined ? "" : b.model;
    ensure(model === "" || validModel(model), "INVALID_MODEL");
    ensure((previous?.version ?? 0) === b.version, "STALE_VERSION");
    const p = {
      id,
      version: (previous?.version ?? 0) + 1,
      name: str(b.name, 100),
      model,
      ...suggestions,
      protocol: b.protocol,
      base: endpoint(str(b.base, 500)),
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
  if (path === "projects") {
    ensure(b.trusted === true && b.version === 0, "TRUST_REQUIRED");
    const root = demo ? await makeDemo() : str(b.root);
    const info = await project(root);
    const existing = projects().find((p) => p.root === info.root);
    const p = {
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
    const goal = str(b.goal),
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
    );
    const agent = demo ? "fixture" : str(b.agent, 50);
    ensure(demo || ["codex", "claude"].includes(agent), "AGENT_UNAVAILABLE");
    const provider = b.provider
      ? providers().find((p) => p.id === b.provider)
      : undefined;
    if (b.provider)
      ensure(
        provider &&
          ((agent === "claude" && provider.protocol === "anthropic") ||
            (agent === "codex" && provider.protocol === "responses")),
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
      title: goal.slice(0, 50),
      mode,
      agent,
      status: "draft",
      version: 0,
      runs: [],
      specs,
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
      t.version === b.version && t.runs.at(-1)?.id === id && busy(t.status),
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
  ensure(!busy(t.status), "TASK_BUSY");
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
        !b.confirmFullAccess,
      "PROJECT_REQUIRED",
    );
  }
  if (action === "review") {
    const r = t.reports.at(-1);
    ensure(
      r &&
        t.status === "needs_review" &&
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
    r.review = b.decision + " · " + now() + " · " + clean(str(b.reason, 500));
    t.status = b.decision === "accepted" ? "accepted" : "check_failed";
    t.notices = [];
    return commit(() => {
      save(t, "review.saved");
      return { task: t };
    });
  }
  if (action === "settings") {
    if (b.title) t.title = str(b.title, 80);
    if (typeof b.archived === "boolean") t.archived = b.archived;
    if (b.checkIds) {
      ensure(b.confirmed === true);
      t.specs = definitions(b.checkIds);
      for (const r of t.reports) r.stale = true;
      if (t.reports.length) t.status = "check_failed";
    }
    if (b.autoRepair !== undefined) {
      ensure(valid(b.autoRepair) && b.autoRepair <= 2);
      t.autoRepair = b.autoRepair;
    }
    return commit(() => {
      save(t, "task.updated");
      return { task: t };
    });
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
    const options = runOptions(b, t, repair);
    if (t.mode === "chat" && options)
      ensure(
        options.permissionMode === "read-only" &&
          options.collaborationMode === "default",
        "PROJECT_REQUIRED",
      );
    const runId = uuid();
    t.runs.push({
      options,
      price: t.price,
      id: runId,
      at: now(),
      message: repair ? repairMessage(t) : b.message ? str(b.message) : t.goal,
      status: "queued",
      parent: t.runs.at(-1)?.id,
      repair,
    });
    t.status = "queued";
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
async function requestKey(t: Task, p: Provider) {
  const id = uuid();
  const key = await new Promise<string>((resolve) => {
    const timer = setTimeout(() => {
      secrets.delete(id);
      resolve("");
    }, 30000);
    secrets.set(id, (s) => {
      clearTimeout(timer);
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
