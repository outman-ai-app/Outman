import assert from "node:assert/strict";
import { createInterface } from "node:readline";
assert.equal(process.cwd(), process.env.CODEX_HOME);
for await (const line of createInterface({ input: process.stdin })) {
  const { method, id, params } = JSON.parse(line);
  if (method === "initialized") continue;
  if (method === "initialize") {
    console.log(JSON.stringify({ id, result: { userAgent: "offline" } }));
    continue;
  }
  assert.equal(method, "model/list");
  if (!params.cursor)
    console.log(
      JSON.stringify({
        id,
        result: {
          data: [
            {
              model: "first",
              supportedReasoningEfforts: [{ reasoningEffort: "medium" }],
              serviceTiers: [{ id: "priority" }],
            },
          ],
          nextCursor: "more",
        },
      }),
    );
  else {
    assert.equal(params.cursor, "more");
    console.log(
      JSON.stringify({
        id,
        result: {
          data: [{ model: "second", description: "should not be returned" }],
          nextCursor: null,
        },
      }),
    );
  }
}
