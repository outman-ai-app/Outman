import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { PGlite } from "@electric-sql/pglite";
import { start, temp } from "./fixtures/service.mjs";
import {
  ensureDatabase,
  migrate,
  config,
  save,
  readCards,
  publish,
} from "../scripts/catalog.ts";

test("database settings require credentials and verified remote TLS", () => {
  const sample = readFileSync("config/catalog.env.example", "utf8");
  assert.throws(() => config(sample), /CONFIG/);
  const input =
    "CATALOG_DB_TYPE=postgres\nCATALOG_DB_HOST=db.example.org\nCATALOG_DB_NAME=test\nCATALOG_DB_USER=test\nCATALOG_DB_PASSWORD='x#y'\n";
  assert.equal(config(input).options.password, "x#y");
  assert.equal(config(input).options.ssl.rejectUnauthorized, true);
  assert.equal(config(input).options.port, 5432);
  assert.throws(() => config(input + "CATALOG_DB_SSL=disable"), /TLS/);
  assert.equal(
    config(
      input.replace("db.example.org", "127.0.0.1") + "CATALOG_DB_SSL=disable",
    ).options.port,
    5432,
  );
});

test("init creates only outman and refuses a database owned by a different role", async () => {
  const statements = [];
  await ensureDatabase(async (sql) => {
    statements.push(sql);
    return { rows: [] };
  });
  assert.equal(statements.length, 2);
  assert.match(statements[1], /CREATE DATABASE outman WITH TEMPLATE template0/);
  await assert.rejects(
    ensureDatabase(async () => ({ rows: [{ owned: false }] })),
    /DB_OWNER/,
  );
  await ensureDatabase(async (sql) => {
    assert.match(sql, /^SELECT/);
    return { rows: [{ owned: true }] };
  });
});

test("PostgreSQL migration, admin edits and native service catalog refresh", async (t) => {
  const db = new PGlite();
  t.after(() => db.close());
  const query = async (sql, args = []) => {
    const r = await db.query(sql, args);
    return { rows: r.rows, count: r.affectedRows };
  };
  await assert.rejects(
    migrate(async (sql, args) => {
      if (sql.startsWith("INSERT")) throw Error("seed error");
      return query(sql, args);
    }),
    /seed error/,
  );
  assert.equal(
    (await query("SELECT to_regclass('outman_model_providers') AS name"))
      .rows[0].name,
    null,
  );
  await migrate(query);
  const [cp] = await readCards(query);
  assert.equal(cp.baseURL, "https://codeproxy.dev/v1");
  assert.equal(cp.category, "official");
  const dir = temp(t);
  const service = await start(t, dir, false);
  assert.deepEqual(await service.api("catalog"), {
    source: "builtin",
    catalogs: [cp],
  });
  writeFileSync(
    join(dir, "providers.v1.json"),
    JSON.stringify([{ ...cp, category: "common" }]),
  );
  assert.equal((await service.api("catalog")).catalogs[0].category, "official");
  writeFileSync(
    join(dir, "providers.v1.json"),
    JSON.stringify([{ ...cp, version: 2, category: "common" }]),
  );
  assert.equal((await service.api("catalog")).catalogs[0].category, "common");
  await save(query, { ...cp, category: "coding", badge: "Plan", sort: 1 });
  await assert.rejects(save(query, cp), /STALE_VERSION/);
  await migrate(query);
  assert.equal((await readCards(query))[0].category, "coding");
  const item = {
    ...cp,
    version: 0,
    baseURL: "https://example.invalid/v1",
    name: "测试",
    category: "common",
    id: "another",
  };
  for (const change of [
    { apiKey: "example" },
    { category: "other" },
    { baseURL: "https://example.invalid/?key=x" },
    { baseURL: "https://user:pass@example.invalid" },
    { enabled: "true" },
    { baseURL: "http://example.invalid" },
    { sort: 2.5 },
  ]) {
    await assert.rejects(save(query, { ...item, ...change }), /INVALID/);
  }
  await save(query, item);
  await save(query, { ...item, id: "first", category: "partner" });
  await save(query, { ...item, id: "official", category: "official" });
  await save(query, { ...item, id: "before", sort: 0 });
  await save(query, { ...item, id: "hidden", enabled: false });
  assert.equal(publish(dir, await readCards(query)), 5);
  const result = await service.api("catalog");
  assert.deepEqual(
    result.catalogs.map((c) => c.id),
    ["official", "first", "before", "another", "codeproxy"],
  );
  assert.equal(result.catalogs.at(-1).badge, "Plan");
  assert.equal(result.source, "database");
  assert.deepEqual((await service.api("providers")).providers, []);
  await service.api("catalog", item, 404);
  await service.stop();
  const restarted = await start(t, dir, false);
  assert.deepEqual(await restarted.api("catalog"), result);
  await save(query, { ...cp, version: 2, enabled: false });
  await migrate(query);
  publish(dir, await readCards(query));
  assert.ok(
    !(await restarted.api("catalog")).catalogs.some(
      (c) => c.id === "codeproxy",
    ),
  );
  publish(dir, []);
  assert.deepEqual((await restarted.api("catalog")).catalogs, []);
  assert.throws(
    () => publish(dir, [cp, { ...cp, apiKey: "bad" }]),
    /INVALID_CATALOG/,
  );
  writeFileSync(join(dir, "providers.v1.json"), "{bad");
  await restarted.api("catalog", undefined, 400);
  assert.equal((await restarted.api("health")).ready, true);
});

test("legacy PostgreSQL seed upgrades once and keeps later category changes", async (t) => {
  const db = new PGlite();
  t.after(() => db.close());
  const query = async (sql, args = []) => {
    const result = await db.query(sql, args);
    return { rows: result.rows, count: result.affectedRows };
  };
  await db.exec(
    readFileSync("database/001_model_providers.sql", "utf8")
      .replace("'official',", "")
      .replace("'official'", "'common'"),
  );
  assert.equal((await readCards(query))[0].category, "common");
  await migrate(query);
  const [upgraded] = await readCards(query);
  assert.equal(upgraded.category, "official");
  assert.equal(upgraded.version, 2);
  await save(query, { ...upgraded, category: "partner" });
  await migrate(query);
  assert.equal((await readCards(query))[0].category, "partner");
});
