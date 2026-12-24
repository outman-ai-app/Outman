// Preloaded only in the loopback integration test, including its storage worker.
import { env } from "../../apps/server/.output/packages/adapters/src/index.ts";
import { join } from "node:path";
env.CODEX_HOME = join(process.cwd(), "test-codex");
env.GIT_ALLOW_PROTOCOL = "file";
