import { effective, type Entry, type Units } from "./cost.ts";

type Item = Entry & { external?: boolean; projectLabel?: string };
type Bucket = Pick<
  Entry,
  "taskId" | "projectId" | "agent" | "provider" | "model" | "repair"
> & {
  external: boolean;
  projectLabel?: string;
  day: number;
  hour: number;
  minute: number;
  count: number;
  units: Units | null;
  priced: number;
  cost: number;
  estimated: boolean;
};

// Number local calendar dates from 1970-01-01. DST days need not be 24 hours.
const dayOf = (d: Date) =>
  Date.UTC(d.getFullYear(), d.getMonth(), d.getDate()) / 86400000;
export function usageSummary(rows: Item[], now = new Date()) {
  const buckets = new Map<string, Bucket>();
  for (const item of rows) {
    const date = new Date(item.at);
    if (!Number.isFinite(date.getTime())) continue;
    const day = dayOf(date),
      hour = date.getHours();
    // Split only the current clock hour for comparisons up to the same minute.
    const minute =
      hour === now.getHours() && date.getMinutes() > now.getMinutes()
        ? now.getMinutes() + 1
        : 0;
    const { taskId, projectId, agent, provider, model, repair, projectLabel } =
      item;
    const external = !!item.external;
    const key = JSON.stringify([
      day,
      hour,
      minute,
      taskId,
      projectId,
      agent,
      provider,
      model,
      repair,
      external,
      !!item.units,
    ]);
    let group = buckets.get(key);
    if (!group) {
      group = {
        day,
        hour,
        minute,
        taskId,
        projectId,
        agent,
        provider,
        model,
        repair,
        external,
        projectLabel,
        count: 0,
        units: item.units ? { input: 0, read: 0, write: 0, output: 0 } : null,
        priced: 0,
        cost: 0,
        estimated: false,
      };
      buckets.set(key, group);
    }
    group.count++;
    if (item.units && group.units) {
      for (const k of ["input", "read", "write", "output"] as const)
        group.units[k] += item.units[k];
    }
    const amount = effective(item);
    if (amount !== null) {
      group.priced++;
      group.cost += amount;
      group.estimated ||= item.paid === undefined;
    }
  }
  return { buckets: [...buckets.values()] };
}

export function usageRecords(rows: Item[], query: Record<string, unknown>) {
  const from = Number(query.firstDay ?? -Infinity),
    to = Number(query.lastDay ?? Infinity);
  const offset = Number(query.offset ?? 0);
  const start =
    query.view === "records" && Number.isSafeInteger(offset) && offset >= 0
      ? offset
      : 0;
  const limit = query.view === "export" ? Infinity : 40;
  const page: Item[] = [];
  let skipped = 0;
  for (let i = rows.length - 1; i >= 0; i--) {
    const item = rows[i];
    const repair = item.external ? "external" : item.repair ? "1" : "0";
    if (query.repair !== undefined && query.repair !== repair) continue;
    const day = dayOf(new Date(item.at));
    if (!(day >= from && day <= to)) continue;
    if (skipped++ < start) continue;
    if (page.length === limit) return { rows: page, more: true };
    page.push(item);
  }
  return { rows: page, more: false };
}
