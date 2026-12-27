export type ScheduleFrequency = 0 | 1 | 2 | 3;

export type SchedulePlan = {
  time: string;
  repeat: ScheduleFrequency;
};

/** Returns the next local-time occurrence. Frequency values follow the existing UI. */
export function nextOccurrence(plan: SchedulePlan, after = new Date()): Date {
  const match = /^(\d{2}):(\d{2})$/.exec(plan.time);
  if (!match || Number(match[1]) > 23 || Number(match[2]) > 59)
    throw new Error("INVALID_SCHEDULE_TIME");
  if (![0, 1, 2, 3].includes(plan.repeat))
    throw new Error("INVALID_SCHEDULE_FREQUENCY");
  const hour = Number(match[1]);
  const minute = Number(match[2]);
  for (let offset = 0; offset <= 7; offset++) {
    const day = new Date(after);
    day.setHours(0, 0, 0, 0);
    day.setDate(day.getDate() + offset);
    const weekday = (day.getDay() + 6) % 7;
    const included = plan.repeat === 0 ||
      (plan.repeat === 1 && weekday < 5) ||
      (plan.repeat === 2 && weekday === 0) ||
      (plan.repeat === 3 && weekday === 4);
    if (!included) continue;
    day.setHours(hour, minute, 0, 0);
    if (day.getTime() > after.getTime()) return day;
  }
  throw new Error("SCHEDULE_OCCURRENCE_NOT_FOUND");
}

// The first run of a scheduled task carries a fixed execution policy.
export interface SchedulePolicy {
  id: string;
  scope: 0 | 1 | 2;
  network: boolean;
  children: boolean;
  roots: string[];
  seconds: number;
  keep: number;
}

export function parseSchedulePolicy(value: unknown): SchedulePolicy {
  const p = value as SchedulePolicy;
  if (!p || typeof p !== "object" || typeof p.id !== "string" ||
      !/^[0-9a-f]{64}$/.test(p.id) || ![0,1,2].includes(p.scope) ||
      typeof p.network !== "boolean" || typeof p.children !== "boolean" ||
      !Array.isArray(p.roots) || p.roots.length > 8 ||
      p.roots.some(r => typeof r !== "string" || !/^[a-z]:[\\/]/i.test(r) || /[\x00-\x1f]/.test(r)) ||
      !Number.isInteger(p.seconds) || p.seconds < 0 || p.seconds > 86400 ||
      ![0,1,5,10,25,50,100,200].includes(p.keep))
    throw Error("INVALID_SCHEDULE");
  return { id:p.id, scope:p.scope, network:p.network, children:p.children,
    roots:[...new Set(p.roots)], seconds:p.seconds, keep:p.keep };
}
