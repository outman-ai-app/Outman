// Optional developer test. npm is supplied by the developer, never by the portable app.
import test from "node:test";
import assert from "node:assert/strict";
import { dirname, join } from "node:path";
import { existsSync, mkdirSync, writeFileSync } from "node:fs";
import { start, temp } from "./fixtures/service.mjs";
import { register, draft, git } from "./fixtures/projects.mjs";

test("preparation installs a local npm dependency offline only in its task", async (t) => {
  const npm = join(
    process.env.OUTMAN_TEST_NODE_HOME || dirname(process.execPath),
    "node_modules",
    "npm",
    "bin",
    "npm-cli.js",
  );
  if (!existsSync(npm))
    return t.skip("Install Node with npm to run this offline test");
  const dir = temp(t);
  const { api, until } = await start(t, dir, false);
  const project = await register(api, dir, "本地依赖 示例");
  const root = project.root;
  mkdirSync(join(root, "fixture"));
  writeFileSync(
    join(root, "fixture", "package.json"),
    JSON.stringify({ name: "fixture", version: "1.0.0", main: "index.js" }),
  );
  writeFileSync(
    join(root, "fixture", "index.js"),
    "module.exports='offline installed'",
  );
  writeFileSync(
    join(root, "package.json"),
    JSON.stringify({
      name: "sample",
      version: "1.0.0",
      private: true,
      dependencies: { fixture: "file:./fixture" },
    }),
  );
  git(root, "add", "package.json", "fixture");
  git(root, "commit", "-qm", "add local package");
  const config = join(dir, "empty-user.npmrc"),
    system = join(dir, "empty-global.npmrc");
  writeFileSync(config, "");
  writeFileSync(system, "");
  const { project: p } = await api("projects/" + project.id + "/preparation", {
    version: project.version,
    confirmed: true,
    steps: [
      {
        program: "node",
        args: [
          npm,
          "install",
          "--offline",
          "--ignore-scripts",
          "--no-audit",
          "--no-fund",
          "--cache",
          join(dir, "npm-cache"),
          "--userconfig",
          config,
          "--globalconfig",
          system,
        ],
        timeout: 30000,
      },
      {
        program: "node",
        args: ["-e", "console.log(require('fixture'))"],
        timeout: 10000,
      },
    ],
  });
  const a = (await draft(api, p, "安装本地包")).task;
  const b = (await draft(api, p, "旁边的任务")).task;
  await api("tasks/" + a.id + "/prepare", {
    version: a.version,
    preparation: {
      confirmed: true,
      projectVersion: p.version,
      ids: p.preparation.map((s) => s.id),
    },
  });
  const done = await until(a.id, "draft", "failed");
  assert.equal(
    done.preparation.status,
    "passed",
    JSON.stringify(done.preparation.steps),
  );
  assert.equal(done.preparation.steps[1].output.trim(), "offline installed");
  assert.ok(
    existsSync(join(a.worktree, "node_modules", "fixture", "index.js")),
  );
  assert.ok(existsSync(join(a.worktree, "package-lock.json")));
  for (const base of [root, b.worktree]) {
    assert.ok(!existsSync(join(base, "node_modules")));
    assert.ok(!existsSync(join(base, "package-lock.json")));
  }
});
