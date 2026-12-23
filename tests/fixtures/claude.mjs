import { once } from "node:events";
process.stdin.resume();
await once(process.stdin, "end");
const send = (x) => console.log(JSON.stringify(x));
if (process.env.ANTHROPIC_BASE_URL)
  await fetch(process.env.ANTHROPIC_BASE_URL + "/v1/messages", {
    method: "POST",
    redirect: "error",
    headers: { "x-api-key": process.env.ANTHROPIC_API_KEY },
    body: JSON.stringify({ model: process.env.ANTHROPIC_MODEL }),
  });
send({ type: "system", subtype: "init", session_id: "claude-test" });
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
