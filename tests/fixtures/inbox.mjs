import assert from "node:assert/strict";
import { mkdirSync } from "node:fs";
import { join } from "node:path";
import { tmpdir } from "node:os";
import { start } from "./service.mjs";
import { register, draft } from "./projects.mjs";

const id = process.argv[2];
if (!/^[a-f0-9]{32}$/.test(id)) throw Error("Invalid UI test id");
const dir = join(tmpdir(), "AW-UI-" + id);
mkdirSync(dir);
const { api, until, stop } = await start({ after() {} }, dir, false);
try {
  const left = await register(api, dir, "日历项目");
  const right = await register(api, dir, "清单项目");
  const a = (await draft(api, left, "核验日期显示")).task;
  const fail = (message) => ({
    program: "node",
    args: ["-e", "console.error('Error: " + message + "');process.exit(7)"],
    timeout: 10000,
  });
  const route = "projects/" + right.id + "/";
  const checked = (
    await api(route + "checks", {
      version: right.version,
      confirmed: true,
      checks: [fail("清单缺少字段")],
      defaults: [],
      criteria: [],
    })
  ).project;
  const b = (
    await api(route + "tasks", {
      version: checked.version,
      agent: "codex",
      goal: "检查清单格式",
      confirmed: true,
      checkIds: [checked.checks[0].id],
    })
  ).task;
  for (const x of [a, b])
    await api("tasks/" + x.id + "/checks", { version: x.version });
  await until(a.id, "needs_review");
  await until(b.id, "check_failed");
  const prepared = (
    await api("projects/" + left.id + "/preparation", {
      version: left.version,
      confirmed: true,
      steps: [fail("日期表不存在")],
    })
  ).project;
  const c = (await draft(api, prepared, "准备日期表")).task;
  await api("tasks/" + c.id + "/prepare", {
    version: c.version,
    preparation: {
      projectVersion: prepared.version,
      confirmed: true,
      ids: prepared.preparation.map((s) => s.id),
    },
  });
  await until(c.id, "failed");
  const feed = await api("inbox");
  assert.deepEqual(
    feed.cards.map((c) => c.id),
    [b.id, c.id, a.id],
  );
  assert.equal(feed.cards[1].preparation, "failed");
} finally {
  await stop();
}
