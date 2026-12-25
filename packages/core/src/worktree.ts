import { join, resolve } from "node:path";
import { existsSync, lstatSync, readFileSync } from "node:fs";
import { env, execute } from "../../adapters/src/index.ts";
import {
  canonical,
  ensure,
  git,
  hash,
  treeIdentity,
  verify,
  within,
  type Tree,
} from "./git.ts";

type ManagedTree = Tree & { id: string };
type Repository = { root: string; common: string };

// A current working directory normally denies delete sharing on Windows.
// Probe handles without moving files. No task content is parsed as shell text.
const probe = String.raw`
$ErrorActionPreference='Stop'
Add-Type -TypeDefinition @"
using System;
using System.IO;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;
public static class WorkspaceHandles {
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
  static extern SafeFileHandle CreateFile(string path,uint access,uint share,IntPtr security,uint disposition,uint flags,IntPtr template);
  public static int Check(string path) {
    var attr=File.GetAttributes(path);
    if((attr & FileAttributes.ReparsePoint)!=0)return 11;
    using(var h=CreateFile(path,0x10000,7,IntPtr.Zero,3,0x02200000,IntPtr.Zero)){
      if(h.IsInvalid)return Marshal.GetLastWin32Error()==32 ? 10 : 12;
    }
    if((attr & FileAttributes.Directory)!=0){
      foreach(var entry in Directory.EnumerateFileSystemEntries(path)){
        int code=Check(entry);
        if(code!=0)return code;
      }
    }
    return 0;
  }
}
"@
exit [WorkspaceHandles]::Check($env:OUTMAN_CHECK_DIR)
`;
async function handles(path: string) {
  ensure(process.platform === "win32" && env.SystemRoot, "WORKTREE_UNVERIFIED");
  const system = join(env.SystemRoot, "System32");
  const result = await execute(
    system,
    join(system, "WindowsPowerShell", "v1.0", "powershell.exe"),
    ["-NoLogo", "-NoProfile", "-NonInteractive", "-Command", probe],
    10000,
    undefined,
    undefined,
    { ...env, OUTMAN_CHECK_DIR: path },
  );
  if (result.exitCode === 10) return "WORKTREE_IN_USE";
  if (result.exitCode === 11) return "UNSAFE_PATH";
  if (result.status !== "passed") return "WORKTREE_UNVERIFIED";
}
function paths(dir: string, p: Repository, t: ManagedTree) {
  const folder = join(dir, "worktrees");
  ensure(
    /^[0-9a-f]{8}-(?:[0-9a-f]{4}-){3}[0-9a-f]{12}$/.test(t.id) &&
      t.worktree === join(folder, t.id) &&
      t.branch === "agent/" + t.id.slice(0, 12) &&
      t.common === p.common &&
      canonical(folder) === folder &&
      canonical(p.root) === p.root &&
      canonical(p.common) === p.common &&
      !within(p.root, folder) &&
      !within(folder, p.root) &&
      !within(folder, p.common),
    "UNSAFE_PATH",
  );
  const admin = join(p.common, "worktrees", t.id);
  const identity = treeIdentity(t.worktree, admin);
  ensure(!t.treeIdentity || t.treeIdentity === identity, "WORKTREE_REPLACED");
  const link = join(t.worktree, ".git");
  function pointer(file: string, base: string, prefix = "") {
    const stat = lstatSync(file);
    ensure(
      stat.isFile() && stat.size < 65536 && canonical(file) === file,
      "UNSAFE_PATH",
    );
    const raw = readFileSync(file, "utf8").trimEnd();
    ensure(raw.startsWith(prefix), "REPO_CHANGED");
    return resolve(base, raw.slice(prefix.length));
  }
  ensure(
    pointer(link, t.worktree, "gitdir: ") === admin &&
      pointer(join(admin, "gitdir"), admin) === link,
    "REPO_CHANGED",
  );
  return { admin, identity };
}
export async function managedPath(dir: string, p: Repository, t: ManagedTree) {
  paths(dir, p, t);
  return verify(t);
}
function changes(root: string) {
  return git(
    root,
    "-c",
    "core.fsmonitor=false",
    "status",
    "--porcelain=v1",
    "-z",
    "--ignore-submodules=none",
    "--untracked-files=all",
    "--ignored=matching",
  );
}
export async function inspectTree(dir: string, p: Repository, t: ManagedTree) {
  const { admin, identity } = paths(dir, p, t);
  const root = await verify(t);
  const common = await git(p.root, "rev-parse", "--git-common-dir");
  ensure(
    canonical(resolve(p.root, common.trim())) === t.common &&
      canonical((await git(p.root, "rev-parse", "--show-toplevel")).trim()) ===
        p.root,
    "REPO_CHANGED",
  );
  const head = (await git(root, "rev-parse", "--verify", "HEAD")).trim();
  const branch =
    t.baseBranch ?? (await git(p.root, "branch", "--show-current")).trim();
  const risks: string[] = [];
  if (
    [
      "locked",
      "index.lock",
      "MERGE_HEAD",
      "CHERRY_PICK_HEAD",
      "REVERT_HEAD",
      "rebase-merge",
      "rebase-apply",
      "sequencer",
      "BISECT_START",
    ].some((name) => existsSync(join(admin, name)))
  )
    risks.push("WORKTREE_LOCKED");
  const target = branch ? "refs/heads/" + branch : "";
  let targetHead = "";
  if (target && branch !== t.branch) {
    targetHead = (
      await git(
        p.root,
        "rev-parse",
        "--verify",
        "--end-of-options",
        target + "^{commit}",
      )
    ).trim();
    const merged = await git(
      p.root,
      "for-each-ref",
      "--contains=" + head,
      "--format=%(refname)",
      target,
    );
    if (!merged.split(/\r?\n/).includes(target))
      risks.push("WORKTREE_UNMERGED");
  } else if (head !== t.base || branch === t.branch)
    risks.push("WORKTREE_UNMERGED");
  const pending = await changes(root);
  const rows = pending.split("\0").filter(Boolean);
  if (rows.some((row) => !row.startsWith("!! "))) risks.push("WORKTREE_DIRTY");
  if (rows.some((row) => row.startsWith("!! "))) risks.push("WORKTREE_IGNORED");
  // Refuse index flags which can make real local edits invisible to git status.
  const tracked = await git(
    root,
    "-c",
    "core.fsmonitor=false",
    "ls-files",
    "-v",
    "-z",
  );
  if (tracked.split("\0").some((row) => row && !row.startsWith("H ")))
    risks.push("WORKTREE_INDEX");
  if (!risks.length) {
    const problem = await handles(root);
    if (problem) risks.push(problem);
  }
  return {
    head,
    branch,
    targetHead,
    risks,
    stamp: hash(JSON.stringify([identity, t.id, head, branch, targetHead])),
  };
}
export async function removeTree(
  dir: string,
  p: Repository,
  t: ManagedTree,
  stamp: string,
  beforeRemove: () => void,
) {
  const state = await inspectTree(dir, p, t);
  ensure(!state.risks.length, state.risks[0]);
  ensure(state.stamp === stamp, "STALE_VERSION");
  // Never force removal, delete the branch, reset, stash, or prune other trees.
  const { identity } = paths(dir, p, t);
  const root = await verify(t);
  const current = (await git(root, "rev-parse", "HEAD")).trim();
  const target = state.branch
    ? (
        await git(
          p.root,
          "rev-parse",
          "--verify",
          "--end-of-options",
          "refs/heads/" + state.branch + "^{commit}",
        )
      ).trim()
    : "";
  ensure(
    current === state.head && target === state.targetHead,
    "STALE_VERSION",
  );
  ensure(!(await changes(root)), "WORKTREE_DIRTY");
  ensure(paths(dir, p, t).identity === identity, "WORKTREE_REPLACED");
  beforeRemove();
  await git(
    p.root,
    "-c",
    "core.fsmonitor=false",
    "worktree",
    "remove",
    "--",
    t.worktree,
  );
  ensure(!existsSync(t.worktree), "WORKTREE_UNVERIFIED");
}
