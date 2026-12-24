import {
  readFileSync,
  writeFileSync,
  renameSync,
  mkdirSync,
  unlinkSync,
} from "node:fs";
import { join } from "node:path";
import { parseEnv } from "node:util";
import { randomUUID } from "node:crypto";
import { Client } from "pg";
import { provider, publicCards } from "../packages/storage/src/catalog.ts";

export function config(input: string) {
  const e = parseEnv(input);
  const type = e.CATALOG_DB_TYPE || "postgres",
    host = e.CATALOG_DB_HOST,
    database = e.CATALOG_DB_NAME,
    user = e.CATALOG_DB_USER,
    password = e.CATALOG_DB_PASSWORD;
  const port = Number(e.CATALOG_DB_PORT || 5432);
  if (
    type !== "postgres" ||
    !host ||
    !/^[a-zA-Z0-9.:-]+$/.test(host) ||
    !Number.isInteger(port) ||
    port < 1 ||
    port > 65535 ||
    !database ||
    !user ||
    !password
  )
    throw Error("CONFIG");
  const mode = e.CATALOG_DB_SSL || "verify-full";
  if (
    mode !== "verify-full" &&
    !(mode === "disable" && ["127.0.0.1", "::1"].includes(host))
  )
    throw Error("TLS");
  const ssl =
    mode === "disable"
      ? (false as const)
      : {
          rejectUnauthorized: true,
          ...(e.CATALOG_DB_CA_FILE
            ? { ca: readFileSync(e.CATALOG_DB_CA_FILE, "utf8") }
            : {}),
        };
  return { type, options: { host, port, database, user, password, ssl } };
}

type Query = (
  sql: string,
  values?: unknown[],
) => Promise<{ rows: unknown[]; count: number }>;
async function connect({ options }: ReturnType<typeof config>): Promise<{
  query: Query;
  close: () => Promise<void>;
}> {
  const conn = new Client({
    ...options,
    options: "-c search_path=public",
    connectionTimeoutMillis: 10000,
    query_timeout: 15000,
  });
  try {
    await conn.connect();
  } catch (error) {
    await conn.end().catch(() => {});
    if (error instanceof Error && /does not support SSL/i.test(error.message))
      throw Error("NO_TLS");
    if (
      error instanceof Error &&
      /connection terminated unexpectedly/i.test(error.message)
    )
      throw Error("DISCONNECTED");
    throw error;
  }
  return {
    query: async (sql, values = []) => {
      const r = await conn.query(sql, values);
      return { rows: r.rows, count: r.rowCount ?? 0 };
    },
    close: () => conn.end(),
  };
}

export async function ensureDatabase(query: Query) {
  const result = await query(
    "SELECT pg_get_userbyid(datdba) = current_user AS owned FROM pg_database WHERE datname = $1",
    ["outman"],
  );
  if (!result.rows.length) {
    await query(
      readFileSync(
        new URL("../database/000_create_database.sql", import.meta.url),
        "utf8",
      ),
    );
  } else if (!(result.rows[0] as { owned: boolean }).owned) {
    throw Error("DB_OWNER");
  }
}

export async function migrate(query: Query) {
  function statements(file: string) {
    const sql = readFileSync(
      new URL("../database/" + file, import.meta.url),
      "utf8",
    );
    const parts = sql
      .replace(/^--.*$/gm, "")
      .split(";")
      .map((s) => s.trim())
      .filter(Boolean);
    if (parts.length !== 2) throw Error("SQL");
    return parts;
  }
  const [create, seed] = statements("001_model_providers.sql");
  const upgrade = statements("002_official_channels.sql");
  await query("BEGIN");
  try {
    await query(create);
    const current = await query(
      "SELECT pg_get_constraintdef(oid) AS definition FROM pg_constraint WHERE conrelid='outman_model_providers'::regclass AND conname='outman_model_providers_category_check'",
    );
    if (
      !String(
        (current.rows[0] as { definition?: string })?.definition,
      ).includes("'official'")
    )
      for (const statement of upgrade) await query(statement);
    await query(seed);
    const result = await query(
      "SELECT id FROM outman_model_providers WHERE id = $1",
      ["codeproxy"],
    );
    if (result.rows.length !== 1) throw Error("SEED");
    await query("COMMIT");
  } catch (e) {
    await query("ROLLBACK");
    throw e;
  }
}

export async function save(query: Query, input: Record<string, unknown>) {
  const create = input.version === 0;
  if (
    !create &&
    ["enabled", "icon", "sort", "badge", "description"].some(
      (key) => !(key in input),
    )
  )
    throw Error("INVALID_CATALOG");
  const card = provider({
    description: "",
    badge: "",
    icon: "",
    sort: 100,
    enabled: true,
    ...input,
    version: create ? 1 : input.version,
  });
  const values = [
    card.name,
    card.baseURL,
    card.category,
    card.description,
    card.badge,
    card.icon,
    card.enabled,
    card.sort,
    card.id,
  ];
  if (create) {
    await query(
      "INSERT INTO outman_model_providers(name,base_url,category,description,badge,icon,enabled,sort_order,id) VALUES($1,$2,$3,$4,$5,$6,$7,$8,$9)",
      values,
    );
  } else {
    const result = await query(
      "UPDATE outman_model_providers SET name=$1,base_url=$2,category=$3,description=$4,badge=$5,icon=$6,enabled=$7,sort_order=$8,version=version+1 WHERE id=$9 AND version=$10",
      [...values, card.version],
    );
    if (result.count !== 1) throw Error("STALE_VERSION");
  }
}

export async function readCards(query: Query) {
  const { rows } = await query(
    "SELECT id,name,base_url,category,description,badge,icon,enabled,sort_order,version FROM outman_model_providers LIMIT 501",
  );
  return rows.map((row) => {
    const r = row as Record<string, unknown>;
    return provider({
      id: r.id,
      name: r.name,
      baseURL: r.base_url,
      category: r.category,
      description: r.description,
      badge: r.badge,
      icon: r.icon,
      sort: r.sort_order,
      enabled: r.enabled,
      version: r.version,
    });
  });
}

export function publish(dir: string, rows: unknown[]) {
  const cards = publicCards(rows);
  const json = JSON.stringify(cards);
  if (Buffer.byteLength(json) > 2_000_000) throw Error("INVALID_CATALOG");
  mkdirSync(dir, { recursive: true });
  const tmp = join(dir, randomUUID() + ".tmp");
  writeFileSync(tmp, json, { flag: "wx", mode: 0o600 });
  try {
    renameSync(tmp, join(dir, "providers.v1.json"));
  } catch (e) {
    unlinkSync(tmp);
    throw e;
  }
  return cards.length;
}

async function main() {
  const mode = process.argv[2];
  if (!["init", "migrate", "save", "sync", "check", "list"].includes(mode))
    throw Error("COMMAND");
  const cfg = config(
    readFileSync(new URL("../.env.catalog.local", import.meta.url), "utf8"),
  );
  if (mode === "check") {
    console.log("本机配置格式有效，未连接数据库。");
    return;
  }
  const dir = process.env.LOCALAPPDATA;
  if ((mode === "sync" || mode === "init") && !dir) throw Error("PROFILE");
  if (mode === "init") {
    if (cfg.options.database !== "outman") throw Error("DB_NAME");
    const admin = await connect({
      ...cfg,
      options: { ...cfg.options, database: "postgres" },
    });
    try {
      await ensureDatabase(admin.query);
    } finally {
      await admin.close();
    }
    console.log("已核对 outman 数据库。");
  }
  const db = await connect(cfg);
  try {
    if (mode === "migrate" || mode === "init") {
      await migrate(db.query);
      console.log("目录表和 CodeProxy 记录已核验。");
      if (mode === "migrate") return;
    }
    if (mode === "save") {
      const input = JSON.parse(readFileSync(process.argv[3], "utf8"));
      await save(db.query, input);
      console.log("服务商已保存。运行 catalog:sync 同步到本机。");
    } else {
      const rows = await readCards(db.query);
      if (mode === "list") console.log(JSON.stringify(rows, null, 2));
      else
        console.log(
          "已同步 " +
            publish(join(dir!, "AgentWorkspace"), rows) +
            " 个启用的服务商。",
        );
    }
  } finally {
    await db.close();
  }
}

if (import.meta.main)
  main().catch((e: unknown) => {
    const errors: Record<string, string> = {
      CONFIG: "请先补全 .env.catalog.local 中的数据库连接信息。",
      DB_NAME: "自动建库仅支持 outman，其他已有库请用 catalog:migrate。",
      DB_OWNER: "同名库属于其他用户，已停止初始化。",
      DISCONNECTED:
        "PostgreSQL 在连接建立前断开，请检查数据库监听、端口和网络访问权限。",
      "42501": "当前数据库账号权限不足。",
      "28P01": "数据库认证失败，请在本机核对账号和密码。",
      ECONNRESET: "数据库连接被重置。",
      ECONNREFUSED: "数据库拒绝了连接。",
      ETIMEDOUT: "数据库连接超时。",
      TLS: "远程数据库必须使用 verify-full 校验证书和主机名。",
      NO_TLS:
        "此 PostgreSQL 端口不支持 TLS，请核对加密端口或使用本地安全隧道。",
      INVALID_CATALOG: "服务商字段无效，请核对公开信息。",
      INVALID_ENDPOINT: "请填写不含凭据、参数和片段的 HTTPS 地址。",
      STALE_VERSION: "记录不存在或版本已变化，请重新读取后再编辑。",
    };
    const key =
      e instanceof Error ? ("code" in e ? String(e.code) : e.message) : "";
    console.error(
      Object.hasOwn(errors, key)
        ? errors[key]
        : "操作失败，请检查配置文件、数据库连接、证书、表权限及记录是否重复。",
    );
    process.exitCode = 1;
  });
