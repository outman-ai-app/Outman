// Test-only data directory. No credential reads or writes. Only the native UI requests a key.
import { DatabaseSync } from "node:sqlite";
import { join, resolve, sep } from "node:path";
import { tmpdir } from "node:os";
import { mkdirSync, writeFileSync, readFileSync, existsSync } from "node:fs";
import { git } from "./projects.mjs";
import { start } from "./service.mjs";
import { Store } from "../../packages/storage/src/index.ts";
import { summarizeRuns } from "../../packages/core/src/cost.ts";
import { markdown } from "../../packages/core/src/review.ts";
import assert from "node:assert/strict";
const [id, action, arg] = process.argv.slice(2);
assert.match(id, /^[a-f0-9]{32}$/);
const local = arg === "loopback" || arg?.startsWith("http://127.0.0.1:");
const dir = join(tmpdir(), (local ? "AW-UI-" : "Outman-smoke-") + id),
  data = local ? dir : join(dir, "AgentWorkspace"),
  file = join(data, "workspace.sqlite");
const base = "https://codeproxy.dev/v1",
  model = "gpt-6.3-astra";
if (action === "prepare") {
  mkdirSync(dir);
  if (!local) mkdirSync(data);
  const home = join(dir, ".codex");
  mkdirSync(home);
  writeFileSync(
    join(home, "config.toml"),
    'check_for_update_on_startup=false\n[windows]\nsandbox="unelevated"\n[features]\nplugins=false\n',
  );
  if (arg !== "paid-chat") {
    const root = join(dir, "sample");
    mkdirSync(root);
    git(root, "init", "-q", "-b", "main");
    git(root, "commit", "--allow-empty", "-qm", "Initial commit");
    const s = await start({ after() {} }, data, false);
    try {
      await s.api("projects", { version: 0, root, trusted: true });
    } finally {
      await s.stop();
    }
  }
  let provider;
  if (arg === "paid-codeproxy" || arg === "paid-chat") {
    const db = new DatabaseSync(
      join(process.env.LOCALAPPDATA, "AgentWorkspace", "workspace.sqlite"),
      { readOnly: true },
    );
    try {
      const rows = db
        .prepare(
          "select doc from providers where json_extract(doc,'$.base')=? and json_extract(doc,'$.model')=? and json_extract(doc,'$.protocol')='responses'",
        )
        .all(base, model);
      assert.equal(rows.length, 1);
      const saved = JSON.parse(rows[0].doc);
      assert.ok(
        !saved.options?.responses &&
          !saved.options?.headerNames &&
          ["auto", "bearer"].includes(saved.options?.auth),
      );
      provider = {
        id: saved.id,
        version: saved.version,
        base,
        model,
        protocol: "responses",
        options: { auth: saved.options.auth },
      };
    } finally {
      db.close();
    }
  } else {
    assert.match(arg, /^http:\/\/127\.0\.0\.1:\d+\/v1$/);
    provider = {
      id: "test_" + id,
      version: 1,
      base: arg,
      model,
      protocol: "responses",
      options: { auth: "bearer" },
    };
  }
  const store = new Store(file);
  store.save("providers", { ...provider, name: "Smoke", models: [model] });
  store.db.close();
} else {
  const db = new DatabaseSync(file, { readOnly: true });
  try {
    const tasks = db
      .prepare("select doc from tasks")
      .all()
      .map((r) => JSON.parse(r.doc));
    assert.ok(tasks.length <= 1);
    const task = tasks[0],
      runs = task?.runs ?? [],
      last = runs.at(-1);
    const cost = db.prepare("select doc from settings where id='cost'").get();
    const entries = cost ? JSON.parse(cost.doc).ledger.entries : [];
    if (action === "report" && local) {
      writeFileSync(
        join(dir, "test-report.md"),
        markdown(task, task.reports.at(-1), entries),
        { flag: "wx" },
      );
    }
    const name = "outman-smoke.txt";
    const expected = "OUTMAN-" + id.slice(0, 8);
    const worktree = task?.worktree;
    if (worktree)
      assert.ok(resolve(worktree).startsWith(join(data, "worktrees") + sep));
    const path = worktree && join(worktree, name);
    const written =
      !!path &&
      existsSync(path) &&
      readFileSync(path, "utf8").trim() === expected;
    const events = db
      .prepare("select doc from events")
      .all()
      .map((r) => JSON.parse(r.doc))
      .filter((e) => e.runId === last?.id);
    const reply = events
      .filter((e) => e.type === "run.output")
      .map((e) => e.payload.text)
      .join("");
    const summary = summarizeRuns(entries);
    console.log(
      JSON.stringify({
        status: task?.status ?? "empty",
        error: last?.error,
        count: runs.length,
        chatReply:
          task?.mode === "chat" &&
          task.goal === "你好" &&
          task.model === model &&
          !!reply.trim(),
        task: task?.id,
        written,
        change: task?.reports.at(-1)?.files?.includes("? " + name) ?? false,
        read: reply.includes(expected),
        calls: events
          .filter(
            (e) => e.type === "run.activity" && e.payload.phase === "start",
          )
          .map((e) => e.payload.name),
        resumed:
          runs.length > 1 &&
          !!last?.session &&
          last.session === runs.at(-2)?.session,
        usage: runs.map((r) => summary[r.id] ?? null),
        approvals: task?.approvals?.filter((a) => !a.decision).length ?? 0,
        isolated: existsSync(join(dir, ".codex", "sessions")),
        defaultSpeed: runs.every((r) => r.options?.fastMode === false),
      }),
    );
  } finally {
    db.close();
  }
}
