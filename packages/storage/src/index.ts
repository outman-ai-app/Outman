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
        item.projectId!,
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
  conversation(task: string, before: number) {
    const rows = this.db
      .prepare(
        `SELECT seq,doc FROM events WHERE task=? AND seq<?
        AND json_extract(doc,'$.type') IN ('run.output','run.activity','approval.created','run.failed','run.interrupted','run.budget_blocked','run.cancelled')
        ORDER BY seq DESC LIMIT 257`,
      )
      .all(task, before);
    const items = rows
      .slice(0, 256)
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
                }
              : type === "run.output"
                ? { text: payload.text }
                : {}),
        };
      });
    return {
      taskId: task,
      items,
      before: rows.length > 256 ? items[0].seq : null,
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
