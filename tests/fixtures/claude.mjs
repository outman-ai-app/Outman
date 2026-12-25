import { createInterface } from "node:readline";
for await (const line of createInterface({ input: process.stdin })) {
  if (JSON.parse(line).type !== "user")
    throw Error("Expected stream-json input");
  break;
}
process.stdin.unref();
const send = (x) => console.log(JSON.stringify(x));
if (process.env.ANTHROPIC_BASE_URL)
  await fetch(process.env.ANTHROPIC_BASE_URL + "/v1/messages", {
    method: "POST",
    redirect: "error",
    headers: { "x-api-key": process.env.ANTHROPIC_API_KEY },
    body: JSON.stringify({ model: process.env.ANTHROPIC_MODEL }),
  });
send({ type: "system", subtype: "init", session_id: "claude-test" });
if (process.argv.includes("--usage-replay")) {
  const stream = (type, fields = {}) =>
    send({ type: "stream_event", event: { type, ...fields } });
  for (const id of ["first", "interrupted"]) {
    const usage = {
      input_tokens: 11,
      output_tokens: 1,
      cache_read_input_tokens: 2,
    };
    stream("message_start", { message: { id, usage } });
    send({ type: "assistant", message: { id, usage, content: [] } });
    stream("message_delta", { usage: { output_tokens: 4 } });
    stream("message_delta", { usage: { output_tokens: 7 } });
    if (id === "first") {
      stream("message_stop");
      stream("message_stop");
      send({ type: "assistant", message: { id, usage, content: [] } });
    }
  }
  process.exitCode = 1;
} else {
  send({
    type: "stream_event",
    event: { delta: { type: "text_delta", text: "Claude answer" } },
  });
  const message = {
    id: "msg1",
    content: [{ type: "text", text: "Claude answer" }],
    usage: { input_tokens: 2, output_tokens: 4 },
  };
  send({ type: "assistant", message });
  send({ type: "assistant", message });
  send({ type: "result", subtype: "success", usage: message.usage });
}
