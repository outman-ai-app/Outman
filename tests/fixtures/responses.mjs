export function streamResponse(res) {
  res.writeHead(200, { "content-type": "text/event-stream" });
  const item = {
    id: "msg_local",
    type: "message",
    role: "assistant",
    content: [{ type: "output_text", text: "local-ok", annotations: [] }],
  };
  for (const event of [
    {
      type: "response.created",
      response: { id: "resp_local", status: "in_progress", output: [] },
    },
    {
      type: "response.output_item.added",
      output_index: 0,
      item: { ...item, content: [] },
    },
    {
      type: "response.output_text.delta",
      item_id: item.id,
      output_index: 0,
      content_index: 0,
      delta: "local-ok",
    },
    { type: "response.output_item.done", output_index: 0, item },
    {
      type: "response.completed",
      response: {
        id: "resp_local",
        status: "completed",
        output: [item],
        usage: { input_tokens: 2, output_tokens: 1, total_tokens: 3 },
      },
    },
  ])
    res.write(
      "event: " + event.type + "\ndata: " + JSON.stringify(event) + "\n\n",
    );
  res.end();
}
