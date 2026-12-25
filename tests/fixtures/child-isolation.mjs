// Observe only children launched by the disposable service. Never log child data.
import childProcess from "node:child_process";
import { syncBuiltinESMExports } from "node:module";
import { basename } from "node:path";
import { appendFileSync } from "node:fs";
const spawn = childProcess.spawn;
childProcess.spawn = function (file, args, options) {
  const name = basename(file).toLowerCase();
  if (["codex.exe", "claude.exe"].includes(name)) {
    const env = options?.env ?? process.env;
    if (
      env.AW_SENTINEL ||
      [...args, ...Object.values(env)].some((v) => /[0-9a-f]{64}/i.test(v))
    )
      throw Error("Unexpected control data in Agent launch");
    appendFileSync("observed.txt", name + "\n");
  }
  return spawn.apply(this, arguments);
};
syncBuiltinESMExports();
