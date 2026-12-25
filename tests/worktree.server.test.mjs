import { test } from "node:test";
import assert from "node:assert/strict";
import { join } from "node:path";
import { spawn } from "node:child_process";
import { once } from "node:events";
import {
  existsSync,
  readFileSync,
  writeFileSync,
  unlinkSync,
  renameSync,
  symlinkSync,
} from "node:fs";
import { randomUUID } from "node:crypto";
import { Store, now } from "../packages/storage/src/index.ts";
import { hash } from "../packages/core/src/git.ts";
import { start, temp } from "./fixtures/service.mjs";
import { register, draft, git } from "./fixtures/projects.mjs";

async function workspace(t, base = "HEAD", check = false) {
  const dir = temp(t),
    server = await start(t, dir, false);
  const { api } = server,
    p = await register(api, dir, "安全 清理");
  const { task } = await draft(api, p, "检查项目", base);
  const path = "tasks/" + task.id + "/",
    url = path + "cleanup";
  let version = task.version;
  assert.equal((await api(path + "worktree")).worktree, task.worktree);
  assert.deepEqual((await api(url)).risks, ["ARCHIVE_REQUIRED"]);
  if (check) {
    await api(path + "checks", { version });
    version = (await server.until(task.id, "needs_review")).version;
  }
  const archived = (await api(path + "settings", { version, archived: true }))
    .task;
  assert.ok(existsSync(task.worktree));
  const body = { version: archived.version, confirmed: true };
  return {
    dir,
    p,
    server,
    api,
    task,
    path,
    url,
    body,
    root: task.worktree,
    file: join(task.worktree, "sample.txt"),
  };
}
test("T16 archived cleanup retains the branch and history, with explicit and idempotent confirmation", async (t) => {
  const { api, p, dir, server, root, task, path, url, body } = await workspace(
    t,
    "发布/一",
    true,
  );
  const state = await api(url);
  assert.deepEqual(state.risks, []);
  assert.equal(state.branch, "发布/一");
  assert.equal(state.head, task.base);
  const another = (await draft(api, p, "另一个任务")).task;
  const main = join(p.root, "sample.txt");
  writeFileSync(main, "不要动原项目");
  const command = { ...body, stamp: state.stamp, commandId: randomUUID() };
  assert.equal(
    (await api(url, { ...command, confirmed: false }, 400)).code,
    "CONFIRM_CLEANUP",
  );
  assert.equal(
    (await api(url, { ...command, worktree: p.root }, 400)).code,
    "CONFIRM_CLEANUP",
  );
  assert.equal(
    (await api(url, { ...command, stamp: "0".repeat(64) }, 409)).code,
    "STALE_VERSION",
  );
  assert.ok(existsSync(root));
  const done = await api(url, command);
  assert.ok(done.cleanedAt);
  assert.deepEqual(await api(url, command), done);
  assert.ok(!existsSync(root));
  assert.ok(existsSync(another.worktree));
  assert.equal(git(p.root, "rev-parse", task.branch), task.base);
  assert.equal(readFileSync(main, "utf8"), "不要动原项目");
  await server.stop();
  const reopened = await start(t, dir, false);
  assert.deepEqual(await reopened.api(url, command), done);
  assert.match(
    (await reopened.api(path + "export")).markdown,
    /工作目录已清理/,
  );
  const after = (await reopened.api(path.slice(0, -1))).task;
  assert.equal(after.reports.length, 1);
  assert.equal(after.archived, true);
  assert.equal(after.status, "needs_review");
  assert.deepEqual((await reopened.api("inbox")).items, []);
  for (const kind of ["diff", "terminal", "worktree", "cleanup"])
    assert.equal(
      (await reopened.api(path + kind, undefined, 400)).code,
      "WORKTREE_CLEANED",
    );
  for (const kind of ["checks", "runs", "review"])
    assert.equal(
      (await reopened.api(path + kind, { version: done.version }, 400)).code,
      "WORKTREE_CLEANED",
    );
  const restored = (
    await reopened.api(path + "settings", {
      version: done.version,
      archived: false,
    })
  ).task;
  assert.equal(restored.archived, false);
  assert.equal(restored.cleanedAt, done.cleanedAt);
  assert.deepEqual((await reopened.api("inbox")).items, []);
  assert.ok(!existsSync(root));
});
test("T16 restart reconciles completed removals without replaying pending ones", async (t) => {
  const { api, p, dir, server, root, task, path, url, body } =
    await workspace(t);
  const kept = (await draft(api, p, "保留任务")).task;
  const other = (
    await api("tasks/" + kept.id + "/settings", {
      version: kept.version,
      archived: true,
    })
  ).task;
  const command = {
    commandId: randomUUID(),
    ...body,
    stamp: (await api(url)).stamp,
  };
  await server.stop();
  const db = new Store(join(dir, "workspace.sqlite"));
  const at = now();
  try {
    for (const item of [{ ...task, version: body.version }, other]) {
      const removed = item.id === task.id;
      db.save("settings", {
        id: "cleanup/" + item.id,
        taskId: item.id,
        version: item.version,
        at,
        command: removed ? command.commandId : randomUUID(),
        digest: hash(JSON.stringify(["POST", url, command])),
      });
    }
  } finally {
    db.db.close();
  }
  git(p.root, "worktree", "remove", "--", root);
  const reopened = await start(t, dir, false);
  const expected = { id: task.id, version: body.version + 1, cleanedAt: at };
  assert.equal((await reopened.api(path.slice(0, -1))).task.cleanedAt, at);
  assert.deepEqual(await reopened.api(url, command), expected);
  assert.equal(
    (await reopened.api("tasks/" + other.id)).task.cleanedAt,
    undefined,
  );
  assert.equal(
    readFileSync(join(other.worktree, "sample.txt"), "utf8"),
    "main",
  );
  assert.equal(
    (await reopened.api("tasks/" + other.id + "/worktree")).worktree,
    other.worktree,
  );
});
test("T16 refuse dirty, ignored, hidden index flags, lock and a commit until merged on original base", async (t) => {
  const { api, p, task, url, body, root, file } = await workspace(t);
  const state = await api(url);
  assert.deepEqual(state.risks, []);
  const confirm = { ...body, stamp: state.stamp };
  writeFileSync(file, "late change");
  assert.equal((await api(url, confirm, 400)).code, "WORKTREE_DIRTY");
  git(root, "update-index", "--assume-unchanged", "sample.txt");
  assert.ok((await api(url)).risks.includes("WORKTREE_INDEX"));
  git(root, "update-index", "--no-assume-unchanged", "sample.txt");
  git(root, "add", "sample.txt");
  assert.ok((await api(url)).risks.includes("WORKTREE_DIRTY"));
  git(root, "commit", "-qm", "change");
  assert.equal((await api(url, confirm, 400)).code, "WORKTREE_UNMERGED");
  git(p.root, "switch", "-qc", "other", task.branch);
  assert.ok((await api(url)).risks.includes("WORKTREE_UNMERGED"));
  git(p.root, "switch", "-q", "main");
  git(p.root, "merge", "--ff-only", task.branch);
  const ignored = join(root, "local.db");
  writeFileSync(join(p.common, "info", "exclude"), "local.db\n");
  writeFileSync(ignored, "keep");
  assert.equal((await api(url, confirm, 400)).code, "WORKTREE_IGNORED");
  assert.equal(readFileSync(ignored, "utf8"), "keep");
  unlinkSync(ignored);
  const added = join(root, "another.txt");
  writeFileSync(added, "keep");
  assert.equal((await api(url, confirm, 400)).code, "WORKTREE_DIRTY");
  unlinkSync(added);
  git(p.root, "worktree", "lock", root);
  assert.ok((await api(url)).risks.includes("WORKTREE_LOCKED"));
  git(p.root, "worktree", "unlock", root);
  assert.equal((await api(url, confirm, 409)).code, "STALE_VERSION");
  assert.equal(readFileSync(file, "utf8"), "late change");
  const current = await api(url);
  assert.deepEqual(current.risks, []);
  await api(url, { ...body, stamp: current.stamp });
  assert.equal(readFileSync(join(p.root, "sample.txt"), "utf8"), "late change");
});
test("T16 external process and replacement junction block cleanup", async (t) => {
  const { api, p, root, url, body } = await workspace(t);
  const state = await api(url);
  assert.deepEqual(state.risks, []);
  const child = spawn(process.execPath, ["-e", "setInterval(()=>{},1000)"], {
    cwd: root,
    windowsHide: true,
    stdio: "ignore",
  });
  await once(child, "spawn");
  try {
    assert.equal(
      (await api(url, { ...body, stamp: state.stamp }, 400)).code,
      "WORKTREE_IN_USE",
    );
    assert.ok(existsSync(join(root, "sample.txt")));
  } finally {
    const exit = once(child, "exit");
    child.kill();
    await exit;
  }
  renameSync(root, root + "-moved");
  symlinkSync(p.root, root, "junction");
  assert.deepEqual((await api(url)).risks, ["UNSAFE_PATH"]);
  assert.equal(
    (await api(url, { ...body, stamp: state.stamp }, 400)).code,
    "UNSAFE_PATH",
  );
  assert.equal(readFileSync(join(p.root, "sample.txt"), "utf8"), "main");
});
