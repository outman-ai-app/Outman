import test from "node:test";
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { existsSync, mkdirSync } from "node:fs";
import { dirname, join } from "node:path";
import { nextOccurrence } from "../packages/core/src/schedule.ts";
import { start, temp } from "./fixtures/service.mjs";
import { draft, register } from "./fixtures/projects.mjs";

test("two scheduled projects share one slot without sharing approvals or worktrees", async (t) => {
  const dir = temp(t);
  const { api, until } = await start(t, dir, false, 0, {
    SystemRoot: process.env.SystemRoot,
    HOME: dir, USERPROFILE: dir, APPDATA: dir, LOCALAPPDATA: dir, TEMP: dir, TMP: dir,
    NODE_OPTIONS: "--import=" + new URL("./fixtures/late-events.mjs", import.meta.url).href,
    Path: [
      process.env.SystemRoot + "\\System32",
      dirname(execFileSync("where.exe", ["git.exe"], {encoding:"utf8"}).split(/\r?\n/)[0]),
    ].join(";"),
  });
  await api("scheduler", {version:0, concurrency:1});
  async function submit(name, id) {
    const p = await register(api, dir, name);
    const {task} = await draft(api, p, name);
    await api("tasks/" + task.id + "/runs", {
      version:task.version,
      options:{permissionMode:"workspace-write", collaborationMode:"default", fastMode:false},
      schedule:{id:id.repeat(64), scope:1, network:false, children:false, roots:[], seconds:900, keep:1},
    });
    return task;
  }
  const a = await submit("schedule-A", "a");
  const pending = await until(a.id, "waiting_approval");
  const b = await submit("schedule-B", "b");
  const queued = await until(b.id, "queued");
  assert.notEqual(a.worktree,b.worktree);
  assert.equal(queued.approvals,undefined);
  assert.equal(queued.runs[0].schedule.id,"b".repeat(64));
  await api("runs/"+pending.runs[0].id+"/interrupt", {version:pending.version,taskId:a.id});
  const stopped = await until(a.id,"cancelled");
  const done = await until(b.id,"needs_review","failed");
  assert.equal(done.status,"needs_review");
  assert.equal(done.runs.length,1);
  assert.equal(stopped.approvals[0].decision,"expired");
  assert.equal(stopped.runs[0].schedule.id,"a".repeat(64));
  assert.ok(!existsSync(join(a.worktree,"value.mjs")));
  assert.ok(existsSync(join(b.worktree,"value.mjs")));
});

test("schedule recurrence calculates next local occurrence for daily, weekdays and weekly days", () => {
  const prior = process.env.TZ;
  process.env.TZ = "UTC";
  try {
    const after = new Date("2026-12-28T08:30:00.000Z"); // Monday
    assert.equal(nextOccurrence({ time: "09:00", repeat: 0 }, after).toISOString(), "2026-12-28T09:00:00.000Z");
    assert.equal(nextOccurrence({ time: "08:00", repeat: 1 }, after).toISOString(), "2026-12-29T08:00:00.000Z");
    const afterOccurrence = new Date("2026-12-28T10:00:00.000Z");
    assert.equal(nextOccurrence({ time: "09:00", repeat: 2 }, afterOccurrence).toISOString(), "2027-01-04T09:00:00.000Z");
    assert.equal(nextOccurrence({ time: "09:00", repeat: 3 }, afterOccurrence).toISOString(), "2027-01-01T09:00:00.000Z");
  } finally {
    if (prior === undefined) delete process.env.TZ;
    else process.env.TZ = prior;
  }
});

test("schedule recurrence rejects invalid local time and frequency", () => {
  assert.throws(() => nextOccurrence({ time: "24:00", repeat: 0 }), /INVALID_SCHEDULE_TIME/);
  assert.throws(() => nextOccurrence({ time: "09:00", repeat: 4 }), /INVALID_SCHEDULE_FREQUENCY/);
});

test("scheduled Codex request is validated without launching a real CLI", async (t) => {
  const dir = temp(t);
  const repo = join(dir, "fixture project");
  mkdirSync(repo);
  const git = (process.env.PATH ?? "")
    .split(";")
    .map((folder) => join(folder, "git.exe"))
    .find(existsSync);
  assert.ok(git, "Git is required for the isolated server fixture");
  execFileSync(git, ["init", "-b", "main", repo], { stdio: "ignore" });
  execFileSync(git, ["-C", repo, "config", "user.name", "Outman Test"], { stdio: "ignore" });
  execFileSync(git, ["-C", repo, "config", "user.email", "outman-test@example.invalid"], { stdio: "ignore" });
  execFileSync(git, ["-C", repo, "-c", "commit.gpgsign=false", "commit", "--allow-empty", "-m", "fixture"], { stdio: "ignore" });
  const env = {
    ...process.env,
    APPDATA: dir,
    CODEX_HOME: join(dir, "codex-home"),
    CLAUDE_CONFIG_DIR: join(dir, "claude-home"),
    PATH: [dirname(git), join(process.env.SystemRoot ?? "C:\\Windows", "System32")].join(";"),
  };
  const { api, until } = await start(t, dir, false, 0, env);
  const { project } = await api("projects", { trusted: true, version: 0, root: repo });
  await api(
    "providers/scheduled-test",
    {
      version: 0,
      name: "Scheduled test provider",
      base: "https://api.example.invalid/v1",
      model: "offline-model",
      protocol: "responses",
      options: { auth: "none" },
    },
    200,
    "PUT",
  );
  const { providers } = await api("providers");
  const provider = providers.find((item) => item.id === "scheduled-test");
  assert.ok(provider);
  const { task } = await api("projects/" + project.id + "/tasks", {
    version: project.version,
    goal: "    scheduled fixture task\n",
    preservePrompt: true,
    agent: "codex",
    provider: provider.id,
    model: "offline-model",
    providerVersion: provider.version,
  });
  const policy = {id:"a".repeat(64),scope:0,network:false,children:false,roots:[],seconds:900,keep:1};
  const options = {permissionMode:"read-only",collaborationMode:"default",fastMode:false};
  for (const invalid of [{scope:2},{network:1},{seconds:86401},{keep:-1},{roots:["relative"]}]) {
    const reply = await api("tasks/" + task.id + "/runs", {
      version:task.version, options, schedule:{...policy,...invalid}
    },400);
    assert.equal(reply.code,"INVALID_SCHEDULE");
  }
  await api("tasks/" + task.id + "/runs", {
    schedule:policy,
    version: task.version,
    options: {
      permissionMode: "read-only",
      collaborationMode: "default",
      fastMode: false,
    },
  });
  const finished = await until(task.id, "needs_review", "check_failed", "failed");
  assert.deepEqual(finished.runs[0].schedule,policy);
  assert.equal(finished.limits.seconds,900);
  assert.equal(finished.runs[0].message,"    scheduled fixture task\n");
  assert.equal(finished.title,"scheduled fixture task");
  assert.equal(finished.runs.length, 1);
  assert.equal(finished.runs[0].options.permissionMode, "read-only");
  assert.equal(finished.runs[0].options.collaborationMode, "default");
  assert.equal(finished.runs[0].options.fastMode, false);
  assert.equal(finished.provider, provider.id);
  assert.equal(finished.model, "offline-model");
  assert.equal(finished.status, "failed");
  assert.match(JSON.stringify(finished.log), /CLI_MISSING|AGENT_UNAVAILABLE/);

  const { task: claudeTask } = await api("projects/" + project.id + "/tasks", {
    version: project.version,
    goal: "scheduled Claude fixture task",
    agent: "claude",
  });
  await api("tasks/" + claudeTask.id + "/runs", { version: claudeTask.version, schedule:policy });
  const failedClaude = await until(claudeTask.id, "failed");
  assert.equal(failedClaude.agent, "claude");
  assert.equal(failedClaude.runs.length, 1);
  assert.equal(failedClaude.runs[0].options, undefined);
  assert.deepEqual(failedClaude.runs[0].schedule,policy);
  const retain = (ids) => api("schedules/retain",{taskId:claudeTask.id, protected:ids});
  assert.equal((await retain([task.id])).archived,0);
  assert.equal((await retain([])).archived,1);
  const archived=(await api("tasks/"+task.id)).task;
  assert.equal(archived.archived,true);
  assert.equal(existsSync(archived.worktree),true);
  assert.equal((await api("tasks/"+claudeTask.id)).task.archived,false);
});
