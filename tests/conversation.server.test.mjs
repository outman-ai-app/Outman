import { test } from "node:test";
import assert from "node:assert/strict";
import { Store } from "../packages/storage/src/index.ts";

test("Conversation paging keeps order, task boundaries and activity types", (t) => {
  const store = new Store(":memory:");
  t.after(() => store.db.close());
  store.save("projects", { id: "project" });
  const task = { id: "task", projectId: "project" };
  store.save("tasks", task);
  const other = { ...task, id: "other" };
  store.save("tasks", other);
  store.transaction(() => {
    for (let i = 0; i < 512; i++) {
      store.event(task, "first", "run.output", { text: String(i) });
      store.event(other, "second", "run.output", { text: "unrelated" });
    }
    store.event(task, "first", "usage.raw", {});
    store.event(task, "first", "run.activity", {
      phase: "output",
      name: "commandExecution",
      itemId: "cmd",
      text: "done",
    });
  });
  const smaller = store.conversation("task", Number.MAX_SAFE_INTEGER, 64);
  assert.equal(smaller.items.length, 64);
  assert.ok(smaller.before > 0);
  const next = store.conversation("task", smaller.before, 64);
  assert.equal(next.items.length, 64);
  assert.ok(next.items.at(-1).seq < smaller.items[0].seq);
  assert.throws(() => store.conversation("task", Number.MAX_SAFE_INTEGER, 257));
  let cursor = Number.MAX_SAFE_INTEGER;
  const items = [];
  while (cursor) {
    const page = store.conversation("task", cursor);
    assert.ok(page.items.length <= 256 && page.items.at(-1).seq < cursor);
    items.unshift(...page.items);
    cursor = page.before;
  }
  const last = items.pop();
  assert.equal(last.itemId, "cmd");
  assert.equal(last.phase, "output");
  assert.deepEqual(
    items.map((x) => x.text),
    Array.from({ length: 512 }, (_, i) => String(i)),
  );
});
