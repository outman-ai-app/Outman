import { parentPort } from "node:worker_threads";
import { scanUsageLogs } from "../../core/src/usage-logs.ts";
parentPort!.on("message", async () => {
  try {
    parentPort!.postMessage(await scanUsageLogs());
  } catch {
    parentPort!.postMessage({ bad: 1, files: 0, rows: [] });
  }
});
