import { Transform } from "node:stream";
import { StringDecoder } from "node:string_decoder";
import type { RunOptions } from "../../core/src/index.ts";

export type ChatTurn = {
  model: string;
  messages: { role: "user" | "assistant"; content: string }[];
  options?: RunOptions;
};

// The CLI initiates the request, but a chat must not transmit its environment,
// tool definitions, project instructions, or any other local context.
export function chatBody(chat: ChatTurn, anthropic: boolean) {
  const { model, messages, options } = chat;
  const instructions =
    "You are a helpful conversational assistant. Answer in the user's language. You cannot access files or run tools.";
  return JSON.stringify(
    anthropic
      ? {
          model,
          stream: true,
          system: instructions,
          messages,
          max_tokens: 8192,
        }
      : {
          model,
          stream: true,
          store: false,
          instructions,
          input: messages,
          tools: [],
          tool_choice: "none",
          ...(options?.reasoningEffort
            ? { reasoning: { effort: options.reasoningEffort } }
            : {}),
          ...(options?.fastMode ? { service_tier: "priority" } : {}),
        },
  );
}

// Re-encode complete, validated SSE frames. No tool item (even in a final
// snapshot or a split UTF-8 chunk) may reach an agent's tool dispatcher.
export function chatStream(anthropic: boolean) {
  const decoder = new StringDecoder("utf8");
  let pending = "";
  function frame(raw: string) {
    const data = raw
      .split(/\r?\n/)
      .filter((l) => l.startsWith("data:"))
      .map((l) => l.slice(5))
      .join("\n")
      .trim();
    if (!data) return "";
    if (data === "[DONE]") return "data: [DONE]\n\n";
    const e = JSON.parse(data);
    const type = e?.type;
    if (typeof type !== "string") throw Error("CHAT_PROTOCOL");
    if (anthropic) {
      if (
        ![
          "message_start",
          "message_delta",
          "message_stop",
          "content_block_start",
          "content_block_delta",
          "content_block_stop",
          "error",
          "ping",
        ].includes(type) ||
        (e.content_block && e.content_block.type !== "text") ||
        (e.delta &&
          type === "content_block_delta" &&
          e.delta.type !== "text_delta") ||
        e.message?.content?.length ||
        e.delta?.stop_reason === "tool_use"
      )
        throw Error("CHAT_TOOL_BLOCKED");
    } else {
      // Discard provider extensions without forwarding them to the CLI.
      // Only explicit tool events and tool items are tool requests.
      if (/^response\.(?:[a-z_]*_call(?:_|\.)|mcp_|tool_)/.test(type))
        throw Error("CHAT_TOOL_BLOCKED");
      if (
        !/^(error|response\.(created|queued|in_progress|completed|failed|incomplete|output_item\.(added|done)|content_part\.(added|done)|output_text\.(delta|done|annotation\.added)|reasoning(_summary)?_(part|text)\.(added|delta|done)|refusal\.(delta|done)))$/.test(
          type,
        )
      )
        return "";
      function allowed(item: { type?: string }) {
        if (!item || typeof item.type !== "string")
          throw Error("CHAT_PROTOCOL");
        if (/(?:_call(?:_|$)|^mcp_|tool_use|^function$)/.test(item.type))
          throw Error("CHAT_TOOL_BLOCKED");
        return item.type === "message" || item.type === "reasoning";
      }
      if (e.item && !allowed(e.item)) return "";
      if (e.response?.output != null)
        e.response.output = e.response.output.filter(allowed);
    }
    return "event: " + type + "\ndata: " + JSON.stringify(e) + "\n\n";
  }
  return new Transform({
    transform(chunk: Buffer, _, cb) {
      try {
        pending += decoder.write(chunk);
        const blocks = pending.split(/\r?\n\r?\n/);
        pending = blocks.pop()!;
        if (pending.length > 4194304) throw Error("CHAT_PROTOCOL");
        for (const block of blocks) this.push(frame(block));
        cb();
      } catch (e) {
        cb(
          e instanceof SyntaxError || e instanceof TypeError
            ? Error("CHAT_PROTOCOL")
            : (e as Error),
        );
      }
    },
    flush(cb) {
      try {
        cb(null, frame(pending + decoder.end()));
      } catch (e) {
        cb(
          e instanceof SyntaxError || e instanceof TypeError
            ? Error("CHAT_PROTOCOL")
            : (e as Error),
        );
      }
    },
  });
}
