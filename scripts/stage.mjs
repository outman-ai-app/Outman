import { cpSync, accessSync } from "node:fs";
const out = "apps/server/.output/";
accessSync(out + "server/index.mjs");
cpSync("apps/server/boot.mjs", out + "boot.mjs");
for (const name of ["storage", "adapters", "core"]) {
  const dir = "packages/" + name + "/src";
  cpSync(dir, out + dir, { recursive: true });
}
