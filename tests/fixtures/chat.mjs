import { createServer } from "node:http";
import { once } from "node:events";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { existsSync, mkdirSync, writeFileSync } from "node:fs";
import { start } from "./service.mjs";
import assert from "node:assert/strict";
const id = process.argv[2];
assert.match(id, /^[a-f0-9]{32}$/);
const dir = join(tmpdir(), "AW-UI-" + id);
mkdirSync(dir);
let calls = 0;
const server = createServer(async (req, res) => {
  let text = "";
  for await (const chunk of req) text += chunk;
  const body = JSON.parse(text);
  const history = [
    { role: "user", content: "你好" },
    { role: "assistant", content: "你好！有什么可以帮你的？" },
    { role: "user", content: "我刚才说了什么？" },
    { role: "assistant", content: "你刚才说了“你好”。" },
    { role: "user", content: "切换后继续" },
    { role: "assistant", content: "已用新模型接续历史" },
    { role: "user", content: "分段输出" },
  ];
  if (
    req.url !== "/v1/responses" ||
    body.model !== (calls >= 2 ? "local-alternate" : "gpt-6.3-astra") ||
    body.tools?.length !== 0 ||
    (calls === 0 && body.reasoning?.effort !== "high") ||
    calls >= 4 ||
    JSON.stringify(body.input) !==
      JSON.stringify(history.slice(0, calls * 2 + 1))
  )
    return res.writeHead(400).end();
  ++calls;
  const parts = calls === 4
    ? [
        "第一段开始\n```js\nconst count = 12;\n```\n" + "历史阅读内容\n".repeat(60) + "第一段结束\n",
        "继续输出\n".repeat(35) + "第二段结束\n",
        "最后一段\n".repeat(35) + "流式输出完成",
      ]
    : [history[calls * 2 - 1].content];
  const reply = parts.join("");
  if (calls === 1) await new Promise((resolve) => setTimeout(resolve, 4300));
  const item = {
    type: "message",
    id: "msg" + calls,
    role: "assistant",
    content: [{ type: "output_text", text: reply, annotations: [] }],
  };
  const response = { id: "resp" + calls, status: "in_progress", output: [] };
  res.writeHead(200, { "content-type": "text/event-stream" });
  for (const event of [
    { type: "response.created", response },
    { type: "response.metadata", trace: "not for CLI" },
    { type: "response.output_item.added", item: { type: "metadata" } },
    {
      type: "response.output_item.added",
      output_index: 0,
      item: { ...item, content: [] },
    },
    ...parts.map((delta) => ({
      type: "response.output_text.delta",
      item_id: item.id,
      output_index: 0,
      content_index: 0,
      delta,
    })),
    { type: "response.output_item.done", output_index: 0, item },
    {
      type: "response.completed",
      response: {
        ...response,
        status: "completed",
        output: [item],
        usage: { input_tokens: 10, output_tokens: 5, total_tokens: 15 },
      },
    },
  ]) {
    if (event.type === "response.output_text.delta" && parts.indexOf(event.delta) > 0) {
      const gate = join(dir, "continue-" + parts.indexOf(event.delta));
      for (let i = 0; i < 600 && !existsSync(gate) && !res.destroyed; i++)
        await new Promise((resolve) => setTimeout(resolve, 50));
      if (!existsSync(gate)) return res.destroy();
    }
    res.write("data: " + JSON.stringify(event) + "\n\n");
  }
  res.end();
});
server.listen(0, "127.0.0.1");
await once(server, "listening");
const app = await start({ after() {} }, dir, false);
try {
  await app.api(
    "providers/chat",
    {
      version: 0,
      name: "本机测试",
      model: "gpt-6.3-astra",
      models: ["local-alternate"],
      base: "http://127.0.0.1:" + server.address().port + "/v1",
      protocol: "responses",
      options: { auth: "none" },
    },
    200,
    "PUT",
  );
} finally {
  await app.stop();
}
writeFileSync(join(dir, "chat-ready"), "ready");
process.stdin.resume();
process.stdin.once("end", () => {
  server.close();
  server.closeAllConnections();
});
