import { createHash } from "node:crypto";
import { join, resolve, relative, basename, isAbsolute } from "node:path";
import {
  realpathSync,
  existsSync,
  mkdirSync,
  statSync,
  readFileSync,
  lstatSync,
} from "node:fs";
import { locate, execute, clean } from "../../adapters/src/index.ts";
export function ensure(
  condition: unknown,
  code = "INVALID_INPUT",
): asserts condition {
  if (!condition) throw Error(code);
}
export const hash = (s: string | Buffer) =>
  createHash("sha256").update(s).digest("hex");
const gitExe = locate("git");
export const gitAvailable = !!gitExe;
export async function git(cwd: string, ...args: string[]) {
  ensure(gitExe, "GIT_MISSING");
  const r = await execute(cwd, gitExe, ["-c", "core.quotepath=false", ...args]);
  ensure(r.status === "passed", "GIT_FAILED");
  ensure(!r.truncated, "DIFF_TOO_LARGE");
  return r.out;
}
export function canonical(dir: string) {
  ensure(isAbsolute(dir) && !dir.startsWith("\\\\"), "INVALID_ROOT");
  return realpathSync.native(dir);
}
export function within(root: string, file: string) {
  const rel = relative(root, file);
  return (
    !isAbsolute(rel) &&
    rel !== ".." &&
    !rel.startsWith("..\\") &&
    !rel.startsWith("../")
  );
}
export async function project(dir: string) {
  ensure(existsSync(dir), "INVALID_ROOT");
  const root = canonical(dir);
  ensure(statSync(root).isDirectory(), "INVALID_ROOT");
  ensure(gitExe, "GIT_MISSING");
  const top = await git(root, "rev-parse", "--show-toplevel").catch(() => {
    throw Error("NOT_GIT");
  });
  ensure(canonical(top.trim()) === root, "SELECT_ROOT");
  const head = await git(root, "rev-parse", "--verify", "HEAD").catch(() => {
    throw Error("EMPTY_REPO");
  });
  return {
    root,
    head: head.trim(),
    name: basename(root),
    common: canonical(
      resolve(root, (await git(root, "rev-parse", "--git-common-dir")).trim()),
    ),
    dirty: !!(await git(root, "status", "--porcelain")),
    branch: (await git(root, "branch", "--show-current")).trim(),
    trees: await git(root, "worktree", "list", "--porcelain"),
  };
}
export async function projectRefs(p: { root: string; common: string }) {
  const info = await project(p.root);
  ensure(info.common === p.common, "REPO_CHANGED");
  const refs = await git(
    p.root,
    "for-each-ref",
    "--sort=refname",
    "--format=%(refname:strip=2)",
    "refs/heads/",
  );
  return { info, branches: refs.split(/\r?\n/).filter(Boolean) };
}

async function resolveBase(root: string, base: string) {
  // Keep the argument a single ref or commit, never a revision expression.
  ensure(
    base.length <= 1024 &&
      base !== "@" &&
      !/^[./-]|[\s\x00-\x1f~^:?*\[\\]|\.\.|@\{|\/\/|\/\./.test(base),
    "INVALID_BASE",
  );
  const sha = await git(
    root,
    "rev-parse",
    "--verify",
    "--end-of-options",
    base + "^{commit}",
  ).catch(() => {
    throw Error("INVALID_BASE");
  });
  return sha.trim();
}
export async function createTree(
  dir: string,
  p: { root: string; common: string },
  id: string,
  base = "HEAD",
) {
  const folder = join(dir, "worktrees");
  mkdirSync(folder, { recursive: true });
  ensure(
    canonical(folder) === folder && !within(p.root, folder),
    "UNSAFE_PATH",
  );
  const info = await project(p.root);
  ensure(info.common === p.common, "REPO_CHANGED");
  const sha = await resolveBase(p.root, base);
  const branch = "agent/" + id.slice(0, 12),
    worktree = join(folder, id);
  await git(p.root, "worktree", "add", "-b", branch, worktree, sha).catch(
    () => {
      throw Error("WORKTREE_FAILED");
    },
  );
  return { branch, worktree, base: sha, common: p.common };
}
export type Tree = {
  worktree: string;
  common: string;
  branch: string;
  base: string;
};
export async function verify(t: Tree) {
  const root = canonical(t.worktree);
  ensure(root === t.worktree, "UNSAFE_PATH");
  const common = (await git(root, "rev-parse", "--git-common-dir")).trim();
  ensure(
    canonical(resolve(root, common)) === t.common &&
      (await git(root, "branch", "--show-current")).trim() === t.branch,
    "REPO_CHANGED",
  );
  return root;
}
const sensitive = /(^|\/)(\.env[^/]*|\.npmrc|id_rsa|[^/]*\.(pem|key|pfx))$/i;
export async function snapshot(t: Tree, specs: unknown) {
  const cwd = await verify(t),
    head = (await git(cwd, "rev-parse", "HEAD")).trim();
  const changes = await git(
    cwd,
    "diff",
    "--no-ext-diff",
    "--no-textconv",
    "--binary",
    t.base,
    "--",
    ".",
    ":(exclude)**/.env*",
    ":(exclude)**/*.pem",
    ":(exclude)**/*.key",
  );
  const index = await git(
    cwd,
    "diff",
    "--cached",
    "--raw",
    "--no-abbrev",
    t.base,
  );
  const untracked = (
    await git(cwd, "ls-files", "--others", "--exclude-standard", "-z")
  )
    .split("\0")
    .filter((x) => x && !sensitive.test(x))
    .sort();
  const files = (await git(cwd, "diff", "--name-status", "-M", t.base))
    .split(/\r?\n/)
    .filter(Boolean);
  let diff = changes;
  const digests = [];
  for (const file of untracked) {
    const path = resolve(cwd, file);
    ensure(
      within(cwd, path) &&
        canonical(path) === path &&
        !lstatSync(path).isSymbolicLink(),
      "UNSAFE_PATH",
    );
    ensure(statSync(path).size < 32e6, "DIFF_TOO_LARGE");
    const bytes = readFileSync(path);
    digests.push([file, hash(bytes)]);
    files.push("? " + file);
    if (diff.length < 128000)
      diff +=
        "\n+++ " +
        file +
        "\n" +
        (bytes.includes(0)
          ? "[binary]"
          : bytes.subarray(0, 128001).toString().replace(/^/gm, "+ "));
  }
  const snapshotId = hash(
    JSON.stringify([t.base, head, index, hash(changes), digests, specs]),
  );
  return {
    snapshotId,
    head,
    files,
    untracked,
    diff: clean(diff.slice(0, 128000)),
    truncated: diff.length > 128000,
  };
}
