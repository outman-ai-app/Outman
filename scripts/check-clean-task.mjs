// Run with the candidate's private Node after Outman has exited.
import { DatabaseSync } from "node:sqlite";
import { execFileSync } from "node:child_process";
import { readFileSync, realpathSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import assert from "node:assert/strict";

const [file, stage, reference] = process.argv.slice(2);
assert.ok(["Empty", "Created", "Restored"].includes(stage));
const db = new DatabaseSync(file, { readOnly: true });
try {
  assert.equal(db.prepare("PRAGMA quick_check").get().quick_check, "ok");
  assert.equal(db.prepare("PRAGMA foreign_key_check").get(), undefined);
  const rows = db.prepare("SELECT id, project, doc FROM tasks").all();
  assert.equal(rows.length, stage === "Empty" ? 0 : 1);
  if (stage !== "Empty") {
    const row = rows[0];
    const { id, projectId, base, branch, worktree, common } = JSON.parse(
      row.doc,
    );
    assert.equal(id, row.id);
    assert.equal(projectId, row.project);
    assert.match(id, /^[a-zA-Z0-9_-]+$/);
    assert.equal(branch, "agent/" + id.slice(0, 12));
    // Windows TEMP may use the 8.3 alias of the profile directory. The
    // storage worker resolves the data directory before creating worktrees.
    const data = realpathSync.native(dirname(file));
    assert.equal(worktree, join(data, "worktrees", id));
    assert.equal(realpathSync.native(worktree), worktree);
    const project = db
      .prepare("SELECT doc FROM projects WHERE id=?")
      .get(projectId);
    const { root } = JSON.parse(project.doc);
    function git(cwd, ...args) {
      return execFileSync("git", ["rev-parse", ...args], {
        cwd,
        encoding: "utf8",
        windowsHide: true,
      }).trim();
    }
    for (const cwd of [root, worktree]) {
      assert.equal(
        realpathSync.native(resolve(cwd, git(cwd, "--git-common-dir"))),
        common,
      );
      assert.equal(realpathSync.native(git(cwd, "--show-toplevel")), cwd);
      assert.equal(git(cwd, "HEAD"), base);
    }
    assert.equal(git(worktree, "--abbrev-ref", "HEAD"), branch);
    assert.notEqual(git(root, "--abbrev-ref", "HEAD"), branch);
    const snapshot = JSON.stringify({
      id,
      projectId,
      root,
      base,
      branch,
      worktree,
      common,
    });
    if (stage === "Created") writeFileSync(reference, snapshot, { flag: "wx" });
    else assert.equal(readFileSync(reference, "utf8"), snapshot);
  }
  console.log(stage, "OK, SQLite tasks:", rows.length);
} finally {
  db.close();
}
