import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { join, resolve } from "node:path";
import { readFileSync, writeFileSync } from "node:fs";
import { test } from "node:test";
import { start, temp } from "./fixtures/service.mjs";
import { draft, git, register } from "./fixtures/projects.mjs";

test("T18 probe checks an offline draft and its Git worktree across restart", async (t) => {
  const dir = temp(t);
  const reference = join(dir, "expected.json");
  function probe(stage, success = true) {
    const result = spawnSync(
      process.execPath,
      [
        resolve("scripts/check-clean-task.mjs"),
        join(dir, "workspace.sqlite"),
        stage,
        reference,
      ],
      { encoding: "utf8", windowsHide: true },
    );
    assert.ifError(result.error);
    assert.equal(result.status, success ? 0 : 1, result.stderr);
    return result.stderr;
  }
  const first = await start(t, dir, false);
  await first.stop();
  probe("Empty");
  assert.match(probe("Created", false), /AssertionError/);
  const second = await start(t, dir, false);
  const project = await register(second.api, dir, "验收 项目");
  const { task } = await draft(second.api, project, "保存草稿");
  await second.stop();
  probe("Created");
  assert.match(probe("Created", false), /EEXIST/);
  assert.match(probe("Empty", false), /AssertionError/);
  const third = await start(t, dir, false);
  assert.equal((await third.api("tasks/" + task.id)).task.id, task.id);
  await third.stop();
  probe("Restored");
  git(task.worktree, "switch", "-qc", "other");
  assert.match(probe("Restored", false), /AssertionError/);
  git(task.worktree, "switch", "-q", task.branch);
  const saved = JSON.parse(readFileSync(reference, "utf8"));
  writeFileSync(reference, JSON.stringify({ ...saved, id: "other" }));
  assert.match(probe("Restored", false), /AssertionError/);
});
