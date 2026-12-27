import { mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { tmpdir } from "node:os";
import { pathToFileURL } from "node:url";
import { empty, record } from "../../packages/core/src/cost.ts";
import { Store } from "../../packages/storage/src/index.ts";
import { start } from "./service.mjs";
import { draft, register } from "./projects.mjs";
export const logs = (dir) => ({
  CODEX_HOME: join(dir, "codex-home"),
  CLAUDE_CONFIG_DIR: join(dir, "claude-home"),
});
export function seedLogs(dir) {
  const roots = logs(dir),
    codex = join(roots.CODEX_HOME, "sessions", "2026", "12", "25"),
    claude = join(roots.CLAUDE_CONFIG_DIR, "projects", "sample");
  mkdirSync(codex, { recursive: true });
  mkdirSync(claude, { recursive: true });
  const today = new Date();
  today.setHours(0, 0, 0, 0);
  const timestamp = today.toISOString();
  const meta = (id) => ({
    type: "session_meta",
    timestamp,
    payload: { id, cwd: join(dir, "报表工具") },
  });
  const count = (n) => ({
    type: "event_msg",
    timestamp,
    payload: {
      type: "token_count",
      info: {
        total_token_usage: {
          input_tokens: n,
          cached_input_tokens: n / 2,
          output_tokens: n / 10,
        },
      },
    },
  });
  const msg = {
    type: "assistant",
    timestamp,
    sessionId: "other",
    cwd: join(dir, "脚本库"),
    message: {
      id: "msg1",
      model: "Claude Sonnet",
      content: "do not collect personal chat",
      usage: {
        input_tokens: 35,
        cache_read_input_tokens: 50,
        cache_creation_input_tokens: 10,
        output_tokens: 5,
      },
    },
  };
  const write = (file, list) =>
    writeFileSync(file, list.map((v) => JSON.stringify(v)).join("\n") + "\n");
  const file = join(codex, "rollout-example.jsonl");
  write(file, [
    meta("one"),
    { type: "turn_context", payload: { model: "Codex", turn_id: "abc" } },
    count(100),
    count(100),
    count(200),
  ]);
  write(join(codex, "rollout-owned.jsonl"), [meta("registered"), count(10000)]);
  write(join(claude, "sample.jsonl"), [msg, msg]);
  return { file, meta, count, timestamp, claude };
}
if (
  process.argv[1] &&
  import.meta.url === pathToFileURL(process.argv[1]).href
) {
  const id = process.argv[2];
  if (!/^[a-f0-9]{32}$/.test(id)) throw Error("Invalid test id");
  const dir = join(tmpdir(), "AW-UI-" + id);
  mkdirSync(dir);
  const { api, stop } = await start({ after() {} }, dir, false);
  let task;
  try {
    const project = await register(api, dir, "日历项目");
    task = (await draft(api, project, "本地用量演示")).task;
  } finally {
    await stop();
  }
  const db = new Store(join(dir, "workspace.sqlite"));
  const at = new Date().toISOString();
  task.runs = [
    {
      id: "demo",
      at,
      end: at,
      session: "registered",
      repair: false,
      message: task.goal,
      status: "answered",
    },
  ];
  task.status = "answered";
  const ledger = empty();
  for (let age = 0; age < 365; age++) {
    if (age > 3 && ((age * 37) % 11 < 4 || (age > 60 && age % 3))) continue;
    for (let hour = 0; hour <= (age ? 22 : new Date().getHours()); hour++) {
      if ((hour >= 2 && hour < 9) || (hour % 3 && age > 0)) continue;
      const date = new Date();
      date.setDate(date.getDate() - age);
      date.setHours(hour, 0, 0, 0);
      const n =
        (age ? 3000 : 110000) *
        (2 + ((age * 19 + hour * 13) % 9)) *
        (hour === 20 ? 4 : 1);
      const model = hour % 3 ? "gpt-6.3-astra" : "gpt-6.1-sol";
      record(ledger, {
        id: "fixture-" + age + "-" + hour,
        runId: "demo",
        agent: "codex",
        at: date.toISOString(),
        projectId: task.projectId,
        taskId: task.id,
        model,
        provider: "default",
        units: { input: n, read: n * 9, write: 0, output: n / 5 },
        repair: false,
        paid: n,
      });
    }
  }
  Object.assign(ledger.entries[0], {
    estimate: 30000,
    paid: 27000,
    providerVersion: 1,
    reconciledAt: at,
  });
  db.save("tasks", task);
  db.save("settings", { id: "cost", days: {}, ledger });
  db.db.close();
  seedLogs(dir);
}
