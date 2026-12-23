import { test } from "node:test";
import assert from "node:assert/strict";
import { join } from "node:path";
import { readFileSync, writeFileSync, readdirSync } from "node:fs";
import { start, temp } from "./fixtures/service.mjs";
import { draft, git, register } from "./fixtures/projects.mjs";

test("T01/T02 local project refs, isolation, dirty root and restart without a model", async (t) => {
  const dir = temp(t);
  const s = await start(t, dir, false);
  const { api } = s;
  const a = await register(api, dir, "项目 A");
  const b = await register(api, dir, "项目 B");
  const path = "projects/" + a.id + "/refs";
  assert.equal(
    (await api("projects/missing/refs", undefined, 404)).code,
    "PROJECT_NOT_FOUND",
  );
  assert.equal((await api(path)).project.dirty, false);
  const p = (await api("projects", { root: a.root, version: 0, trusted: true }))
    .project;
  assert.equal(p.id, a.id);
  assert.equal(p.version, a.version + 1);
  assert.equal(
    (await draft(api, a, "stale", "HEAD", 409)).code,
    "STALE_VERSION",
  );
  const file = join(p.root, "sample.txt");
  const dirty = "不要带入\r\n未提交";
  writeFileSync(file, dirty);
  const refs = await api(path);
  assert.deepEqual(refs.branches, ["main", "发布/一"]);
  assert.equal(refs.project.version, p.version);
  assert.equal(refs.project.dirty, true);
  const ref = "refs/heads/发布/一";
  const sha = git(p.root, "rev-parse", ref);
  for (const base of [
    "unknown",
    "-q",
    "HEAD^",
    "HEAD~1",
    "main..HEAD",
    "@",
    "HEAD@{0}",
    ":sample.txt",
  ]) {
    assert.equal(
      (await draft(api, p, "invalid", base, 400)).code,
      "INVALID_BASE",
    );
  }
  assert.deepEqual(readdirSync(join(dir, "worktrees")), []);
  const x = (await draft(api, p, "甲", ref)).task;
  const y = (await draft(api, p, "乙", "发布/一")).task;
  assert.notEqual(x.worktree, y.worktree);
  assert.notEqual(x.branch, y.branch);
  for (const task of [x, y]) {
    assert.equal(task.status, "draft");
    assert.deepEqual(task.runs, []);
    assert.equal(task.base, sha);
    assert.equal(git(task.worktree, "rev-parse", "HEAD"), sha);
    assert.equal(readFileSync(join(task.worktree, "sample.txt"), "utf8"), "一");
  }
  assert.equal(readFileSync(file, "utf8"), dirty);
  assert.equal(git(p.root, "branch", "--show-current"), "main");
  const z = (await draft(api, b, "丙", b.head)).task;
  assert.equal(z.projectId, b.id);
  assert.equal(readFileSync(join(z.worktree, "sample.txt"), "utf8"), "main");
  await s.stop();
  const reopened = await start(t, dir, false);
  assert.equal((await reopened.api("projects")).projects.length, 2);
  assert.equal((await reopened.api(path)).project.dirty, true);
  for (const task of [x, y, z]) {
    const restored = (await reopened.api("tasks/" + task.id)).task;
    assert.equal(restored.projectId, task.projectId);
    assert.equal(restored.worktree, task.worktree);
  }
});
