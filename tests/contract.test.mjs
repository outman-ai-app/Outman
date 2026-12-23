import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import Ajv from "ajv";
const json = (name) =>
  JSON.parse(readFileSync("contracts/v1/" + name + ".json"));
test("T22 v1 SSE native shared example", () => {
  const validate = new Ajv().compile(json("event.schema")),
    event = json("event");
  assert.ok(validate(event));
  assert.equal(event.payload.text, "中文 / Hello");
  assert.equal(validate({ ...event, seq: 0 }), false);
  assert.ok(validate({ ...event, type: "future.event" }));
});
