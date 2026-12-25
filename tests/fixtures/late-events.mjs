// Only replace the external adapter in this test's storage worker.
import { registerHooks } from "node:module";
import { isMainThread } from "node:worker_threads";
import { existsSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { setTimeout as wait } from "node:timers/promises";
if (!isMainThread)
  registerHooks({
    resolve(specifier, context, next) {
      const result = next(specifier, context);
      if (
        context.parentURL?.endsWith("/storage/src/worker.ts") &&
        result.url.endsWith("/adapters/src/codex.ts")
      ) {
        const replay = new URL(import.meta.url);
        replay.searchParams.set("original", result.url);
        return { url: replay.href, shortCircuit: true };
      }
      return result;
    },
  });
const original = new URL(import.meta.url).searchParams.get("original");
export const { chooseBinary, probe } = original ? await import(original) : {};
let turn = 0;
export async function codex(input, hooks) {
  const key = "turn-" + ++turn;
  hooks.session("isolated");
  const usage = (inputTokens) =>
    hooks.usage(key, {
      inputTokens,
      outputTokens: 0,
      cachedInputTokens: 0,
      cacheWriteInputTokens: 0,
    });
  if (turn === 1) {
    hooks.text("before-stop");
    await hooks.approve("pending", "test");
    if (input.signal.aborted) {
      for (const total of [100, 150, 150, 120]) usage(total);
      input.signal.throwIfAborted();
    }
    throw Error("UNEXPECTED_APPROVAL");
  }
  hooks.text(key);
  usage(turn * 100);
  if (turn === 2) {
    // Deliver after the automatic repair has been manually accepted.
    void (async () => {
      for (let i = 0; i < 800; i++) {
        if (existsSync("accepted.flag")) {
          hooks.text("stale-body");
          hooks.session("stale-session");
          hooks.activity("end", "stale-tool", "stale-output", "late");
          const denied = !(await hooks.approve("stale", "old-approval"));
          for (const total of [350, 350, 220]) usage(total);
          writeFileSync("delivered.flag", String(denied));
          return;
        }
        await wait(50);
      }
    })();
  }
  writeFileSync(join(input.cwd, "value.mjs"), "export default " + turn);
}
