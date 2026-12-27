import { ensure } from "./git.ts";
export type Units = {
  input: number;
  read: number;
  write: number;
  output: number;
};
export type Price = { id: string; rates: Partial<Units>; perRequest?: number };
export type Entry = {
  id: string;
  runId: string;
  taskId: string;
  projectId: string;
  at: string;
  agent: string;
  provider: string;
  model: string;
  repair: boolean;
  units: Units | null;
  price?: Price;
  estimate: number | null;
  paid?: number;
  providerVersion?: number;
  requestHash?: string;
  billHash?: string;
  reconciledAt?: string;
  cli?: number;
};
export type Ledger = {
  entries: Entry[];
  watermarks: Record<string, Units>;
  alerts: string[];
};
export const empty = (): Ledger => ({
  entries: [],
  watermarks: {},
  alerts: [],
});
const keys = ["input", "read", "write", "output"] as const;
export const valid = (x: unknown): x is number =>
  Number.isSafeInteger(x) && Number(x) >= 0;
export function normalize(
  raw: Record<string, number>,
  inclusive: boolean,
): Units | null {
  const input = inclusive ? raw.inputTokens : raw.input_tokens,
    output = inclusive ? raw.outputTokens : raw.output_tokens;
  const read = inclusive ? raw.cachedInputTokens : raw.cache_read_input_tokens,
    write = inclusive
      ? raw.cacheWriteInputTokens
      : raw.cache_creation_input_tokens;
  if (
    ![input, output, read, write].every(valid) ||
    (inclusive && input < read + write)
  )
    return null;
  return {
    input: inclusive ? input - read - write : input,
    output,
    read,
    write,
  };
}
// Rates are integer microdollars per million tokens, amount is rounded once per request.
export function estimate(units: Units | null, price?: Price) {
  if (!units || !price) return null;
  let amount = 0n;
  for (const k of keys) {
    const rate = price.rates[k];
    if (!valid(units[k]) || (units[k] && !valid(rate))) return null;
    amount += BigInt(units[k]) * BigInt(rate ?? 0);
  }
  const total = Number((amount + 500000n) / 1000000n) + (price.perRequest ?? 0);
  ensure(valid(total));
  return total;
}
export function delta(
  ledger: Ledger,
  scope: string,
  total: Units,
  resumed = false,
) {
  const old = ledger.watermarks[scope];
  if (!old) {
    ledger.watermarks[scope] = { ...total };
    return resumed ? null : total;
  }
  const diff = { ...total };
  for (const k of keys) {
    diff[k] = Math.max(0, total[k] - old[k]);
    old[k] = Math.max(total[k], old[k]);
  }
  return diff;
}
export function record(ledger: Ledger, item: Omit<Entry, "estimate">) {
  const previous = ledger.entries.find((e) => e.id === item.id);
  if (previous) return previous;
  const e = { ...item, estimate: estimate(item.units, item.price) };
  ledger.entries.push(e);
  return e;
}
export function reconcile(ledger: Ledger, id: string, paid: number) {
  const row = ledger.entries.find((e) => e.id === id);
  ensure(row && valid(paid), "UNKNOWN_BILL");
  ensure(row.paid === undefined || row.paid === paid, "BILL_CONFLICT");
  row.paid = paid;
}
export const effective = (e: Entry) => e.paid ?? e.estimate ?? e.cli ?? null;
export function totals(rows: Entry[]) {
  const known = rows.map(effective).filter((n) => n !== null);
  return {
    micros: known.length ? known.reduce((a, b) => a + b, 0) : null,
    missing: rows.length - known.length,
  };
}
export function summarizeRuns(rows: Entry[]) {
  const groups = new Map<string, Entry[]>();
  for (const row of rows) {
    if (!groups.has(row.runId)) groups.set(row.runId, []);
    groups.get(row.runId)!.push(row);
  }
  return Object.fromEntries(
    Array.from(groups, ([runId, entries]) => {
      const units = { input: 0, read: 0, write: 0, output: 0 };
      for (const entry of entries)
        if (entry.units) for (const k of keys) units[k] += entry.units[k];
      const { micros, missing } = totals(entries);
      return [
        runId,
        {
          units: entries.every((e) => e.units) ? units : null,
          micros: missing ? null : micros,
          estimated: entries.some((e) => e.paid === undefined),
        },
      ];
    }),
  );
}
export type Limits = {
  task?: number;
  day?: number;
  month?: number;
  seconds?: number;
  retries?: number;
};
export function period(at: string) {
  const d = new Date(at);
  const month = d.getFullYear() + "-" + (d.getMonth() + 1);
  return { month, day: month + "-" + d.getDate() };
}
export function budget(
  l: Ledger,
  taskId: string,
  projectId: string,
  limits: Limits,
  at: string,
) {
  const date = period(at);
  const alerts: string[] = [];
  let blocked = false;
  let incomplete = false;
  for (const kind of ["task", "day", "month"] as const) {
    const cap = limits[kind];
    if (cap === undefined) continue;
    ensure(valid(cap) && cap > 0, "INVALID_LIMIT");
    const scope =
      kind === "task"
        ? taskId
        : kind === "day"
          ? projectId + date.day
          : date.month;
    const sum = totals(
      l.entries.filter((e) =>
        kind === "task"
          ? e.taskId === taskId
          : kind === "day"
            ? e.projectId === projectId && period(e.at).day === date.day
            : period(e.at).month === date.month,
      ),
    );
    if (sum.missing) incomplete = true;
    const spent = sum.micros ?? 0;
    for (const pct of [80, 100]) {
      const key = kind + ":" + scope + ":" + pct;
      if (
        BigInt(spent) * 100n >= BigInt(cap) * BigInt(pct) &&
        !l.alerts.includes(key)
      ) {
        l.alerts.push(key);
        alerts.push(key);
      }
    }
    if (spent >= cap) blocked = true;
  }
  return { blocked, incomplete, alerts };
}
