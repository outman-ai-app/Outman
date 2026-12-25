import { createInterface } from "node:readline";
import { setTimeout as wait } from "node:timers/promises";
const reply = (x) => process.stdout.write(JSON.stringify(x) + "\r\n");
let initialized = false;
const threadId = "thread-test",
  turnId = "turn-test";
for await (const line of createInterface({ input: process.stdin })) {
  const { method, id, result, params } = JSON.parse(line);
  if (method === "initialize") reply({ id, result: { userAgent: "offline" } });
  else if (method === "initialized") initialized = true;
  else if (method?.startsWith("thread/") && initialized) {
    if (method === "thread/resume" && params.threadId !== threadId)
      process.exit(2);
    reply({ id, result: { thread: { id: threadId } } });
  } else if (method === "turn/start") {
    reply({ id, result: { turn: { id: turnId } } });
    reply({ method: "unknown" });
    const bytes = Buffer.from(
      JSON.stringify({
        method: "item/agentMessage/delta",
        params: { threadId, turnId, delta: "你好" },
      }) + "\r\n",
    );
    process.stdout.write(bytes.subarray(0, -6));
    await wait(10);
    process.stdout.write(bytes.subarray(-6));
    reply({
      method: "item/commandExecution/requestApproval",
      id: 22,
      params: { threadId, turnId, command: "echo hello" },
    });
  } else if (method === "turn/interrupt") {
    await wait(120);
    const usage = (inputTokens, target = turnId) =>
      reply({
        method: "thread/tokenUsage/updated",
        params: {
          threadId,
          turnId: target,
          tokenUsage: {
            total: {
              inputTokens,
              outputTokens: 1,
              cachedInputTokens: 0,
              cacheWriteInputTokens: 0,
            },
          },
        },
      });
    usage(100);
    reply({
      method: "turn/completed",
      params: { threadId, turn: { id: turnId, status: "interrupted" } },
    });
    await wait(25);
    usage(900, "unrelated");
    reply({
      method: "item/agentMessage/delta",
      params: { threadId, turnId, delta: "stale" },
    });
    usage(150);
    usage(150);
    usage(120);
  } else if (id === 22) {
    if (result.decision === "accept") {
      const item = { id: "exec1", type: "commandExecution" };
      reply({ method: "item/started", params: { threadId, turnId, item } });
      reply({
        method: "item/commandExecution/outputDelta",
        params: { threadId, turnId, itemId: item.id, delta: "hello" },
      });
      reply({ method: "item/completed", params: { threadId, turnId, item } });
      for (const [id, paths] of [
        ["file1", ["a", "b", "a"]],
        ["file2", ["b"]],
      ])
        reply({
          method: "item/completed",
          params: {
            threadId,
            turnId,
            item: {
              id,
              type: "fileChange",
              status: "completed",
              changes: paths.map((path) => ({ path })),
            },
          },
        });
      reply({
        method: "item/completed",
        params: {
          threadId,
          turnId,
          item: { ...item, id: "exec2", exitCode: 1 },
        },
      });
    }
    reply({
      method: "item/agentMessage/delta",
      params: { threadId, turnId, delta: result.decision },
    });
    reply({
      method: "thread/tokenUsage/updated",
      params: { threadId, turnId, tokenUsage: { total: { inputTokens: 100 } } },
    });
    reply({
      method: "turn/completed",
      params: { threadId, turn: { id: turnId, status: "completed" } },
    });
  }
}
