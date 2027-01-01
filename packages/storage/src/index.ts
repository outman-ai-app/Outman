import { DatabaseSync, type SQLInputValue } from "node:sqlite";
import { randomUUID } from "node:crypto";
import { existsSync, copyFileSync, readFileSync } from "node:fs";
export const now = () => new Date().toISOString();
const migrations = [
  "CREATE TABLE projects(id TEXT PRIMARY KEY, doc TEXT NOT NULL); CREATE TABLE tasks(id TEXT PRIMARY KEY,project TEXT REFERENCES projects(id),doc TEXT NOT NULL); CREATE TABLE events(seq INTEGER PRIMARY KEY AUTOINCREMENT,eventId TEXT UNIQUE,task TEXT REFERENCES tasks(id),doc TEXT NOT NULL);CREATE INDEX task_events ON events(task,seq); CREATE TABLE commands(id TEXT PRIMARY KEY,digest TEXT NOT NULL,result TEXT NOT NULL);",
  "CREATE TABLE providers(id TEXT PRIMARY KEY,doc TEXT NOT NULL);CREATE INDEX task_project ON tasks(project);CREATE TABLE settings(id TEXT PRIMARY KEY,doc TEXT NOT NULL);",
  readFileSync(
    new URL("./migrations/001_model_catalog.sql", import.meta.url),
    "utf8",
  ),
  readFileSync(
    new URL("./migrations/002_provider_versions.sql", import.meta.url),
    "utf8",
  ),
];
export class Store {
  db: DatabaseSync;
  constructor(file: string) {
    const existed = existsSync(file);
    this.db = new DatabaseSync(file);
    this.db.exec("PRAGMA foreign_keys=ON; PRAGMA busy_timeout=3000;");
    const version = Number(this.one("PRAGMA user_version")?.user_version);
    if (version > migrations.length) throw Error("NEWER_SCHEMA");
    if (existed && version < migrations.length) {
      this.db.exec("PRAGMA wal_checkpoint(TRUNCATE)");
      copyFileSync(file, file + ".v" + version + ".bak");
    }
    this.transaction(() => {
      for (let i = version; i < migrations.length; i++)
        this.db.exec(migrations[i] + " PRAGMA user_version=" + (i + 1));
    });
    this.db.exec("PRAGMA journal_mode=WAL;");
  }
  one(sql: string, ...args: SQLInputValue[]) {
    return this.db.prepare(sql).get(...args);
  }
  run(sql: string, ...args: SQLInputValue[]) {
    return this.db.prepare(sql).run(...args);
  }
  transaction<T>(f: () => T) {
    this.db.exec("BEGIN IMMEDIATE");
    try {
      const value = f();
      this.db.exec("COMMIT");
      return value;
    } catch (e) {
      this.db.exec("ROLLBACK");
      throw e;
    }
  }
  list<T>(
    table: "projects" | "tasks" | "providers" | "settings" | "model_catalog",
  ): T[] {
    return this.db
      .prepare("SELECT doc FROM " + table + " ORDER BY rowid")
      .all()
      .map((r) => JSON.parse(String(r.doc)));
  }
  save(
    table: "projects" | "tasks" | "providers" | "settings",
    item: { id: string; projectId?: string },
  ) {
    const doc = JSON.stringify(item);
    if (table === "tasks")
      this.run(
        "INSERT INTO tasks VALUES(?,?,?) ON CONFLICT(id) DO UPDATE SET doc=excluded.doc",
        item.id,
        item.projectId === "chat" ? null : item.projectId!,
        doc,
      );
    else
      this.run(
        "INSERT INTO " +
          table +
          " VALUES(?,?) ON CONFLICT(id) DO UPDATE SET doc=excluded.doc",
        item.id,
        doc,
      );
  }
  event(
    t: { id: string; projectId: string },
    runId: string | null,
    type: string,
    payload: unknown,
  ) {
    const eventId = randomUUID();
    this.run(
      "INSERT INTO events(eventId,task,doc) VALUES(?,?,?)",
      eventId,
      t.id,
      JSON.stringify({
        eventId,
        projectId: t.projectId,
        taskId: t.id,
        runId,
        type,
        at: now(),
        payload,
      }),
    );
  }
  // Called inside the command transaction. Keep usage and a content-free
  // tombstone so event cursors advance and old commands cannot replay text.
  deleteChat(id: string) {
    this.run("DELETE FROM events WHERE task=?", id);
    this.run(
      "UPDATE commands SET result=? WHERE json_extract(result,'$.task.id')=? OR json_extract(result,'$.id')=?",
      JSON.stringify({ deleted: id }),
      id,
      id,
    );
    this.run("DELETE FROM tasks WHERE id=?", id);
    const eventId = randomUUID();
    this.run(
      "INSERT INTO events(eventId,task,doc) VALUES(?,NULL,?)",
      eventId,
      JSON.stringify({
        eventId,
        projectId: "chat",
        taskId: id,
        runId: null,
        type: "task.deleted",
        at: now(),
        payload: {},
      }),
    );
  }
  // Replay only completed exchanges from this chat, never tool events or failed prompts.
  chatMessages(task: import("../../core/src/index.ts").Task) {
    const messages: import("../../adapters/src/chat.ts").ChatTurn["messages"] =
      [{ role: "user", content: task.runs.at(-1)!.message }];
    const read = this.db.prepare(
      "SELECT json_extract(doc,'$.payload.text') AS text FROM events WHERE task=? AND json_extract(doc,'$.runId')=? AND json_extract(doc,'$.type')='run.output' ORDER BY seq",
    );
    let remaining = 64000 - messages[0].content.length;
    for (const run of task.runs.slice(0, -1).reverse()) {
      if (run.status !== "answered") continue;
      const reply = read
        .all(task.id, run.id)
        .map((r) => r.text)
        .join("");
      remaining -= run.message.length + reply.length;
      if (remaining < 0) break;
      if (reply)
        messages.unshift(
          { role: "user", content: run.message },
          { role: "assistant", content: reply },
        );
    }
    return messages;
  }
  conversation(task: string, before: number, pageSize = 256) {
    if (!Number.isSafeInteger(pageSize) || pageSize < 1 || pageSize > 256)
      throw new Error("Invalid conversation page size");
    const rows = this.db
      .prepare(
        `SELECT seq,doc FROM events WHERE task=? AND seq<?
        AND json_extract(doc,'$.type') IN ('run.output','run.activity','approval.created','run.failed','run.interrupted','run.budget_blocked','run.cancelled')
        ORDER BY seq DESC LIMIT ?`,
      )
      .all(task, before, pageSize + 1);
    const items = rows
      .slice(0, pageSize)
      .reverse()
      .map((row) => {
        const { runId, type, at, payload } = JSON.parse(String(row.doc));
        return {
          seq: Number(row.seq),
          runId,
          type,
          at,
          ...(type === "approval.created"
            ? { approvalId: payload.id }
            : type === "run.activity"
              ? {
                  phase: payload.phase,
                  name: payload.name,
                  itemId: payload.itemId,
                  text: payload.text,
                  files: payload.files,
                  failed: payload.failed,
                  declined: payload.declined,
                }
              : type === "run.output"
                ? { text: payload.text }
                : {}),
        };
      });
    return {
      taskId: task,
      items,
      before: rows.length > pageSize ? items[0].seq : null,
    };
  }
  events(after: number) {
    return this.db
      .prepare("SELECT seq,doc FROM events WHERE seq>? ORDER BY seq LIMIT 64")
      .all(after)
      .map((r) => ({ ...JSON.parse(String(r.doc)), seq: r.seq }));
  }
  last() {
    return Number(this.one("SELECT max(seq) AS seq FROM events")?.seq || 0);
  }
}
