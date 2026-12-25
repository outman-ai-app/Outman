import { join } from "node:path";
import { tmpdir } from "node:os";
import { mkdirSync, writeFileSync } from "node:fs";
import { pathToFileURL } from "node:url";
import { start } from "./service.mjs";
import { register } from "./projects.mjs";

export async function reviewDraft(api, dir, slow = false) {
  const p = await register(api, dir, "验收测试");
  const route = "projects/" + p.id + "/";
  const check = (script) => ({
    program: "node",
    args: ["-e", script],
    timeout: 60000,
  });
  const middle = slow
    ? "require('fs').mkdirSync('node_modules',{recursive:true});require('fs').appendFileSync('node_modules/check-start','1');setInterval(()=>{},1000)"
    : "console.error('Error: invalid date');process.exit(7)";
  const { project } = await api(route + "checks", {
    version: p.version,
    confirmed: true,
    defaults: [],
    criteria: [],
    checks: [
      check(middle),
      check("require('fs').writeFileSync('not-run.txt','late')"),
    ],
  });
  const ids = project.checks.map((x) => x.id);
  const { task } = await api(route + "tasks", {
    version: project.version,
    agent: "codex",
    confirmed: true,
    goal: slow ? "停止独立检查" : "验收日期格式",
    checkIds: ["node-version", ...ids.slice(0, slow ? 2 : 1)],
    criteria: ["中文日期正确", "海外时区核验"],
  });
  if (slow) writeFileSync(join(task.worktree, ".gitignore"), "node_modules/\n");
  return task;
}
if (
  process.argv[1] &&
  import.meta.url === pathToFileURL(process.argv[1]).href
) {
  const id = process.argv[2];
  if (!/^[a-f0-9]{32}$/.test(id)) throw Error("Invalid test id");
  const dir = join(tmpdir(), "AW-UI-" + id);
  mkdirSync(dir);
  const { api, until, stop } = await start({ after() {} }, dir, false);
  try {
    const slow = process.argv[3] === "slow";
    const task = await reviewDraft(api, dir, slow);
    if (!slow) {
      await api("tasks/" + task.id + "/checks", { version: task.version });
      await until(task.id, "check_failed");
    }
  } finally {
    await stop();
  }
}
