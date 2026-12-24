// Loopback only. The disposable marker is exchanged over a private test pipe.
import { createServer } from "node:http";
import { randomUUID } from "node:crypto";
const marker = randomUUID();
let calls = 0,
  expected;
const server = createServer(async (req, res) => {
  if (
    req.method !== "POST" ||
    req.url !== "/v1/responses" ||
    req.headers.authorization !== "Bearer " + marker
  )
    return res.writeHead(401).end();
  let body = "";
  for await (const chunk of req) body += chunk;
  const input = JSON.parse(body);
  if (input.model !== "gpt-6.3-astra") return res.writeHead(400).end();
  ++calls;
  const tools = (input.tools ?? []).map((t) => t.name);
  if (!tools.length) tools.push("exec_command");
  if (calls === 4) {
    const output = input.input.find(
      (t) => t.call_id === "check" && t.type === "function_call_output",
    )?.output;
    if (!JSON.stringify(output ?? "").includes(expected)) {
      return res.writeHead(400).end();
    }
  }
  if (calls === 1) expected = body.match(/OUTMAN-[a-f0-9]{8}/)?.[0];
  if (!expected) return res.writeHead(400).end();
  const output = calls === 4 ? expected : "local-verified";
  const tool = calls === 1 || calls === 3;
  const item =
    calls === 1 && tools.includes("apply_patch")
      ? {
          type: "custom_tool_call",
          name: "apply_patch",
          id: "patch",
          call_id: "create",
          status: "completed",
          input:
            "*** Begin Patch\n*** Add File: outman-smoke.txt\n+" +
            expected +
            "\n*** End Patch\n",
        }
      : tool
        ? {
            type: "function_call",
            name: tools.includes("exec_command")
              ? "exec_command"
              : "shell_command",
            id: calls === 1 ? "write" : "verify",
            call_id: calls === 1 ? "create" : "check",
            arguments: JSON.stringify({
              [tools.includes("exec_command") ? "cmd" : "command"]:
                calls === 1
                  ? "Set-Content -Encoding ascii -LiteralPath outman-smoke.txt -Value " +
                    expected
                  : "Get-Content -LiteralPath outman-smoke.txt",
            }),
          }
        : {
            id: "msg" + calls,
            type: "message",
            role: "assistant",
            content: [{ type: "output_text", text: output, annotations: [] }],
          };
  const id = "resp" + calls;
  res.writeHead(200, { "content-type": "text/event-stream" });
  for (const event of [
    {
      type: "response.created",
      response: { id, status: "in_progress", output: [] },
    },
    {
      type: "response.output_item.added",
      output_index: 0,
      item: tool ? item : { ...item, content: [] },
    },
    ...(tool
      ? []
      : [
          {
            type: "response.output_text.delta",
            item_id: item.id,
            output_index: 0,
            content_index: 0,
            delta: output,
          },
        ]),
    { type: "response.output_item.done", output_index: 0, item },
    {
      type: "response.completed",
      response: {
        id,
        status: "completed",
        output: [item],
        usage: {
          input_tokens: 11,
          output_tokens: 3,
          total_tokens: 14,
          billed_cost_usd: "0.000029",
        },
      },
    },
  ])
    res.write(
      "event: " + event.type + "\ndata: " + JSON.stringify(event) + "\n\n",
    );
  res.end();
});
server.listen(0, "127.0.0.1", () =>
  console.log(
    JSON.stringify({
      base: "http://127.0.0.1:" + server.address().port + "/v1",
      marker,
    }),
  ),
);
process.stdin.on("data", () => console.log(calls));
process.stdin.on("end", () => server.close());
