import { readFileSync, statSync } from "node:fs";
import { join } from "node:path";
import { endpoint } from "../../adapters/src/claude.ts";
import type { Store } from "./index.ts";

const groups = ["official", "partner", "common", "coding"];
const fields = [
  "id",
  "name",
  "baseURL",
  "category",
  "description",
  "badge",
  "icon",
  "enabled",
  "sort",
  "version",
];
export function provider(raw: unknown) {
  function invalid(): never {
    throw Error("INVALID_CATALOG");
  }
  if (!raw || typeof raw !== "object" || Array.isArray(raw)) invalid();
  const r = raw as Record<string, unknown>;
  if (Object.keys(r).some((k) => !fields.includes(k))) invalid();
  function field(key: string, limit: number, optional = false) {
    const v = r[key];
    if (
      typeof v !== "string" ||
      (!optional && !v.trim()) ||
      v.length > limit ||
      /[\x00-\x1f\x7f\u202a-\u202e\u2066-\u2069]/u.test(v)
    )
      invalid();
    return v.trim();
  }
  const id = field("id", 64),
    category = field("category", 16),
    baseURL = endpoint(field("baseURL", 500));
  if (
    !/^[a-z0-9][a-z0-9_-]*$/.test(id) ||
    !groups.includes(category) ||
    !baseURL.startsWith("https://") ||
    baseURL.length > 500 ||
    typeof r.enabled !== "boolean" ||
    typeof r.sort !== "number" ||
    !Number.isInteger(r.sort) ||
    Math.abs(r.sort) > 2147483647 ||
    typeof r.version !== "number" ||
    !Number.isInteger(r.version) ||
    r.version < 1 ||
    r.version > 2147483647
  )
    invalid();
  return {
    id,
    name: field("name", 100),
    baseURL,
    category,
    description: field("description", 300, true),
    badge: field("badge", 40, true),
    icon: field("icon", 8, true),
    enabled: r.enabled,
    sort: r.sort,
    version: r.version,
  };
}
export type ProviderCard = ReturnType<typeof provider>;
export function publicCards(rows: unknown) {
  if (!Array.isArray(rows) || rows.length > 500) throw Error("INVALID_CATALOG");
  // Older desktop snapshots contain the original unedited CodeProxy seed.
  // Do not override any subsequent category choice made by an administrator.
  const cards = rows
    .map(provider)
    .map((card) =>
      card.id === "codeproxy" &&
      card.baseURL === "https://codeproxy.dev/v1" &&
      card.category === "common" &&
      card.version === 1
        ? { ...card, category: "official" }
        : card,
    );
  if (new Set(cards.map((c) => c.id)).size !== cards.length)
    throw Error("INVALID_CATALOG");
  return cards
    .filter((c) => c.enabled)
    .sort(
      (a, b) =>
        groups.indexOf(a.category) - groups.indexOf(b.category) ||
        a.sort - b.sort ||
        a.id.localeCompare(b.id, "en"),
    );
}

// The desktop service never opens a network database or processes DB credentials.
export function catalog(dir: string, store: Store) {
  const file = join(dir, "providers.v1.json");
  const stat = statSync(file, { throwIfNoEntry: false });
  if (stat) {
    if (!stat.isFile() || stat.size > 2_000_000) throw Error("INVALID_CATALOG");
    return {
      catalogs: publicCards(JSON.parse(readFileSync(file, "utf8"))),
      source: "database",
    };
  }
  return {
    catalogs: publicCards(store.list("model_catalog")),
    source: "builtin",
  };
}
