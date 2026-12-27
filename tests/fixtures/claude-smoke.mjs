import { DatabaseSync } from "node:sqlite";
import { existsSync, mkdirSync, readFileSync } from "node:fs";
import { join, resolve, sep } from "node:path";
import { tmpdir } from "node:os";
import { Store } from "../../packages/storage/src/index.ts";
import { summarizeRuns } from "../../packages/core/src/cost.ts";
import { git } from "./projects.mjs";
import { start } from "./service.mjs";

const [id, action] = process.argv.slice(2);
if (!/^[a-f0-9]{32}$/.test(id ?? "")) throw Error("INVALID_TEST_ID");
const dir = join(tmpdir(), "AW-UI-" + id);
const data = dir;
const file = join(data, "workspace.sqlite");
const model = "claude-sonnet-4-6";
const marker = "OUTMAN-" + id.slice(0, 8);

if (action === "prepare") {
  if (existsSync(dir)) throw Error("TEST_PROFILE_EXISTS");
  mkdirSync(data, { recursive: true });
  const sourceFile = join(process.env.LOCALAPPDATA, "AgentWorkspace", "workspace.sqlite");
  const source = new DatabaseSync(sourceFile, { readOnly: true });
  let selected;
  try {
    const matches = source
      .prepare("select doc from providers where json_extract(doc,'$.base')=?")
      .all("https://codeproxy.dev/v1")
      .map((row) => JSON.parse(row.doc))
      .filter((provider) => provider.models?.includes(model));
    if (matches.length !== 1) throw Error("EXPECTED_ONE_SAVED_CLAUDE_MODEL_CHANNEL");
    selected = matches[0];
  } finally {
    source.close();
  }

  const store = new Store(file);
  store.save("providers", {
    id: selected.id,
    version: selected.version,
    name: selected.name,
    base: selected.base,
    model,
    protocol: "anthropic",
    protocols: ["anthropic", "responses"],
    options: {
      ...selected.options,
      balance: "off",
      quota: "off",
    },
    models: selected.models,
  });
  store.db.close();

  const root = join(dir, "sample");
  mkdirSync(root, { recursive: true });
  await git(root, "init", "-q", "-b", "main");
  await git(
    root,
    "-c",
    "user.name=Test",
    "-c",
    "user.email=test@example.invalid",
    "-c",
    "commit.gpgsign=false",
    "commit",
    "--allow-empty",
    "-qm",
    "Initial",
  );
  const service = await start({ after() {} }, data, false);
  try {
    const saved = await service.api("providers");
    if (saved.providers.length !== 1 || saved.providers[0].id !== selected.id)
      throw Error("ISOLATED_CHANNEL_NOT_PERSISTED");
    await service.api("projects", { root, version: 0, trusted: true });
  } finally {
    await service.stop();
  }
  console.log(JSON.stringify({ ready: true, model, data }));
} else if (action === "state") {
  const store = new Store(file);
  try {
    const tasks = store.list("tasks");
    if (tasks.length > 1) throw Error("UNEXPECTED_TASK_COUNT");
    const task = tasks[0];
    const entries = store.one("SELECT doc FROM settings WHERE id='cost'");
    const ledger = entries ? JSON.parse(String(entries.doc)).ledger.entries : [];
    const usage = task ? summarizeRuns(ledger) : {};
    const name = "outman-claude-smoke.txt";
    const expected = "OUTMAN-" + id.slice(0, 8);
    const filePath = task?.worktree && join(task.worktree, name);
    if (task?.worktree)
      if (!resolve(task.worktree).startsWith(join(data, "worktrees") + sep))
        throw Error("UNSAFE_TEST_WORKTREE");
    const events = task
      ? store.db
          .prepare("select doc from events where task=? order by seq")
          .all(task.id)
          .map((row) => JSON.parse(String(row.doc)))
          .filter((event) => event.runId === task.runs.at(-1)?.id)
      : [];
    const reply = events
      .filter((event) => event.type === "run.output")
      .map((event) => event.payload.text)
      .join("");
    console.log(
      JSON.stringify({
        status: task?.status ?? "empty",
        error: task?.runs.at(-1)?.error,
        runs: task?.runs.length ?? 0,
        model: task?.model,
        agent: task?.agent,
        written:
          !!filePath &&
          existsSync(filePath) &&
          readFileSync(filePath, "utf8").trim() === expected,
        read: reply.includes(expected),
        change: task?.reports.at(-1)?.files?.includes("? " + name) ?? false,
        toolCalls: events
          .filter(
            (event) =>
              event.type === "run.activity" && event.payload.phase === "start",
          )
          .map((event) => event.payload.name),
        usage: task?.runs.map((run) => usage[run.id] ?? null) ?? [],
      }),
    );
  } finally {
    store.db.close();
  }
} else {
  throw Error("UNKNOWN_ACTION");
}
