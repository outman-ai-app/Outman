import test from "node:test";
import assert from "node:assert/strict";
import { start, temp } from "./fixtures/service.mjs";

test("T07 T15 configured parallelism, draining, restart and repair limits", async (t) => {
  const dir = temp(t);
  const { api, until, stop } = await start(t, dir);
  const { project } = await api("projects", { trusted: true, version: 0 });
  const create = async (goal) => {
    const { task } = await api("projects/" + project.id + "/tasks", {
      version: project.version,
      goal,
      mode: "copy",
    });
    await api("tasks/" + task.id + "/runs", { version: task.version });
    return task.id;
  };
  const initial = (await api("health")).scheduler;
  assert.equal(initial.concurrency, 2);
  for (const value of [0, 9, 1.5, "2"])
    await api("scheduler", { version: 0, concurrency: value }, 400);
  const set = (version, concurrency, status) =>
    api("scheduler", { version, concurrency }, status);
  await set(0, 1);
  await set(0, 2, 409);
  const first = await create("a");
  await until(first, "waiting_approval");
  const second = await create("b");
  await until(second, "queued");
  await set(1, 2);
  const b = await until(second, "waiting_approval");
  await set(2, 1);
  const third = await create("c");
  const interrupt = async (a) => {
    await api("runs/" + a.runs.at(-1).id + "/interrupt", {
      version: a.version,
      taskId: a.id,
    });
    return until(a.id, "cancelled");
  };
  await interrupt(await until(first, "waiting_approval"));
  assert.equal((await api("tasks/" + third)).task.status, "queued");
  const cancelled = await interrupt(b);
  await until(third, "waiting_approval");
  await interrupt(await until(third, "waiting_approval"));
  const path = "tasks/" + second + "/settings";
  await api(path, { version: cancelled.version, autoRepair: 11 }, 400);
  const enabled = (
    await api(path, { version: cancelled.version, autoRepair: 4 })
  ).task;
  assert.equal(enabled.autoRepair, 4);
  await api(path, { version: enabled.version, autoRepair: 0 });
  await stop();
  const fresh = await start(t, dir);
  assert.equal((await fresh.api("health")).scheduler.concurrency, 1);
  const restored = (await fresh.api("tasks/" + second)).task;
  assert.equal(restored.autoRepair, 0);
  assert.equal(restored.repairLimit, 4);
});
