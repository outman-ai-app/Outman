import { createInterface } from "node:readline";
import { spawn } from "node:child_process";
import { tmpdir } from "node:os";
const scenario = process.argv[2];
const output = (x) => process.stdout.write(JSON.stringify(x) + "\n");
let approval;
for await (const line of createInterface({ input: process.stdin })) {
  const m = JSON.parse(line);
  if (m.method === "initialize")
    output({ id: m.id, result: { userAgent: "edge-fixture" } });
  else if (m.method === "initialized") {
    output({
      method: "item/agentMessage/delta",
      params: { threadId: "other", turnId: "other-turn", delta: "LEAK" },
    });
    output({
      method: "item/agentMessage/delta",
      params: { threadId: "edge-thread", turnId: "old-turn", delta: "LEAK" },
    });
    output({ id: 1, result: { userAgent: "duplicate" } });
  } else if (m.method === "thread/start")
    output({ id: m.id, result: { thread: { id: "edge-thread" } } });
  else if (m.method === "turn/start") {
    output({ id: m.id, result: { turn: { id: "edge-turn" } } });
    if (scenario === "cross-thread" || scenario === "reject-hook") {
      approval = 72;
      output({
        id: approval,
        method: "item/commandExecution/requestApproval",
        params: {
          threadId: scenario === "cross-thread" ? "other" : "edge-thread",
          turnId: "edge-turn",
          command: "touch forbidden",
        },
      });
    } else if (scenario === "cross-turn") {
      output({
        method: "item/agentMessage/delta",
        params: {
          threadId: "edge-thread",
          turnId: "edge-turn-old",
          delta: "LEAK",
        },
      });
      output({
        method: "turn/completed",
        params: {
          threadId: "edge-thread",
          turn: { id: "old-turn", status: "completed" },
        },
      });
      output({
        method: "turn/completed",
        params: {
          threadId: "edge-thread",
          turnId: "edge-turn",
          turn: { id: "edge-turn", status: "completed" },
        },
      });
    } else if (scenario === "inherited-pipes") {
      spawn(process.execPath, ["-e", "setTimeout(() => {}, 4000)"], {
        cwd: tmpdir(),
        stdio: ["ignore", "inherit", "inherit"],
        windowsHide: true,
      }).unref();
      output({
        method: "turn/completed",
        params: {
          threadId: "edge-thread",
          turnId: "edge-turn",
          turn: { id: "edge-turn", status: "completed" },
        },
      });
    } else if (scenario === "final-only") {
      const send = (method, params) =>
        output({
          method,
          params: { threadId: "edge-thread", turnId: "edge-turn", ...params },
        });
      send("item/agentMessage/delta", { itemId: "a", delta: "one" });
      for (const [id, text] of [
        ["a", "one"],
        ["b", "two"],
        ["b", "two"],
      ])
        send("item/completed", { item: { type: "agentMessage", id, text } });
      send("turn/completed", {
        turn: { id: "edge-turn", status: "completed" },
      });
    } else if (scenario === "failed-turn") {
      output({
        method: "turn/completed",
        params: {
          threadId: "edge-thread",
          turnId: "edge-turn",
          turn: { id: "edge-turn", status: "failed" },
        },
      });
    }
  } else if (m.id === 72) {
    if (scenario === "cross-thread" && m.result?.decision !== "decline")
      process.exit(3);
    output({
      method: "item/agentMessage/delta",
      params: { threadId: "edge-thread", turnId: "edge-turn", delta: "SAFE" },
    });
    output({
      method: "turn/completed",
      params: {
        threadId: "edge-thread",
        turnId: "edge-turn",
        turn: { id: "edge-turn", status: "completed" },
      },
    });
  }
}
