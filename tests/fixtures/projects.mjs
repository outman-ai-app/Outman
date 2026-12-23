import { execFileSync } from "node:child_process";
import { mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { tmpdir } from "node:os";
import { pathToFileURL } from "node:url";
import { start } from "./service.mjs";

export function git(cwd, ...args) {
  return execFileSync(
    "git",
    [
      "-c",
      "user.name=Test",
      "-c",
      "user.email=test@example.invalid",
      "-c",
      "commit.gpgsign=false",
      ...args,
    ],
    { cwd, windowsHide: true, encoding: "utf8" },
  ).trim();
}
export async function register(api, dir, name) {
  const root = join(dir, name);
  mkdirSync(root);
  git(root, "init", "-q", "-b", "main");
  const file = join(root, "sample.txt");
  writeFileSync(file, "main");
  git(root, "add", "sample.txt");
  git(root, "commit", "-qm", "base");
  git(root, "switch", "-qc", "发布/一");
  writeFileSync(file, "一");
  git(root, "commit", "-qam", "release");
  git(root, "switch", "-q", "main");
  return (await api("projects", { root, version: 0, trusted: true })).project;
}

export async function draft(api, p, goal, base = "HEAD", status = 200) {
  return api(
    "projects/" + p.id + "/tasks",
    { version: p.version, goal, base, agent: "codex", checkIds: [] },
    status,
  );
}

if (
  process.argv[1] &&
  import.meta.url === pathToFileURL(process.argv[1]).href
) {
  const id = process.argv[2];
  if (!/^[a-f0-9]{32}$/.test(id)) throw Error("Invalid UI test id");
  const dir = join(tmpdir(), "AW-UI-" + id);
  mkdirSync(dir);
  const s = await start({ after() {} }, dir, false);
  try {
    for (const name of ["项目 A", "项目 B"]) {
      const p = await register(s.api, dir, name);
      await draft(s.api, p, name + " 的历史");
    }
  } finally {
    await s.stop();
  }
}
