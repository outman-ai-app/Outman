import { createReadStream } from "node:fs";
import { lstat, readdir } from "node:fs/promises";
import { createHash } from "node:crypto";
import { homedir } from "node:os";
import { join, win32, isAbsolute } from "node:path";
import { createZstdDecompress } from "node:zlib";
import { createInterface } from "node:readline";
import { clean } from "../../adapters/src/index.ts";
import { normalize, valid, type Units } from "./cost.ts";

type Agent = "codex" | "claude";
type Sample = {
  session: string;
  folder: string;
  projectLabel: string;
  agent: Agent;
  model: string;
  units: Units;
  at: string;
  id: string;
  runId: string;
};
type FileData = { stamp: string; rows: Sample[]; bad: number };
const key = (s: string) =>
  createHash("sha256").update(s).digest("hex").slice(0, 32);
const str = (v: unknown) => (typeof v === "string" ? v.trim() : "");
const name = (s: string) =>
  clean(s)
    .replace(/[\x00-\x1f]/g, "")
    .slice(0, 96);
export const location = (path: string) =>
  key(
    win32
      .normalize(path)
      .replace(/[\\/]$/, "")
      .toLowerCase(),
  );
export const owner = (agent: string, session: string) =>
  key(agent + "/" + session);
const cache = new Map<string, FileData>();
const numberKeys = [
  "input_tokens",
  "output_tokens",
  "cached_input_tokens",
  "cache_read_input_tokens",
  "cache_write_input_tokens",
  "cache_creation_input_tokens",
];
function units(raw: any, agent: Agent) {
  if (
    !raw ||
    !valid(raw.input_tokens) ||
    !valid(raw.output_tokens) ||
    numberKeys.some((k) => raw[k] != null && !valid(raw[k]))
  )
    return null;
  return agent === "codex"
    ? normalize(
        {
          inputTokens: raw.input_tokens,
          outputTokens: raw.output_tokens,
          cachedInputTokens:
            raw.cached_input_tokens ?? raw.cache_read_input_tokens ?? 0,
          cacheWriteInputTokens: raw.cache_write_input_tokens ?? 0,
        },
        true,
      )
    : normalize(
        {
          input_tokens: raw.input_tokens,
          output_tokens: raw.output_tokens,
          cache_read_input_tokens: raw.cache_read_input_tokens ?? 0,
          cache_creation_input_tokens: raw.cache_creation_input_tokens ?? 0,
        },
        false,
      );
}
async function readLog(
  path: string,
  agent: Agent,
  stamp: string,
): Promise<FileData> {
  const data: FileData = { stamp, rows: [], bad: 0 };
  const source = createReadStream(path, { highWaterMark: 128 * 1024 });
  const input = path.endsWith(".zst")
    ? source.pipe(createZstdDecompress())
    : source;
  if (input !== source) source.on("error", (error) => input.destroy(error));
  const lines = createInterface({ input, crlfDelay: Infinity });
  let session = "",
    cwd = "",
    model = "",
    turn = "",
    cutoff = 0;
  let total: Units | undefined;
  // A rollout may contain both response records and a cumulative token_count.
  // Only cancel matching increments within the same turn.
  const fields = ["input", "output", "read", "write"] as const;
  const equal = (a: Units, b: Units) => fields.every((k) => a[k] === b[k]);
  const responses = new Set<string>();
  let pending: Units[] = [];
  let previous: Units | undefined;
  const emit = (at: string, id: string, u: Units, run: string) => {
    if (!session || !id || !Object.values(u).some(Boolean)) return;
    data.rows.push({
      agent,
      projectLabel: cwd ? name(win32.basename(cwd)) : "",
      session: owner(agent, session),
      folder: cwd ? location(cwd) : "",
      model: name(model) || "unknown",
      id: key(agent + ":" + id),
      at,
      units: u,
      runId: key(agent + ":" + session + ":" + run),
    });
  };

  try {
    for await (const line of lines) {
      if (!line.trim()) continue;
      if (line.length > 4 * 1024 * 1024) {
        data.bad++;
        continue;
      }
      if (!line.includes('"type"')) continue;
      if (
        line.endsWith("}") &&
        !(agent === "claude"
          ? line.includes('"assistant"') && line.includes('"usage"')
          : /"(session_meta|turn_context|token_usage_record|thread_settings_applied|token_count)"/.test(
              line,
            ))
      )
        continue;
      try {
        const v = JSON.parse(line);
        const time = Date.parse(v.timestamp);
        if (agent === "claude") {
          if (
            v.type !== "assistant" ||
            !v.message?.usage ||
            !Number.isFinite(time)
          )
            continue;
          const m = v.message;
          session = str(v.forkedFrom?.sessionId) || str(v.sessionId);
          const id = str(m.id) || str(v.requestId) || str(v.uuid);
          const u = units(m.usage, agent);
          if (!u || !id || !session) {
            data.bad++;
            continue;
          }
          cwd = str(v.cwd);
          model = str(m.model);
          emit(new Date(time).toISOString(), id, u, id);
          continue;
        }
        const p = v.payload;
        if (v.type === "session_meta") {
          if (session !== str(p.id)) {
            total = previous = undefined;
            cutoff = 0;
            pending = [];
            turn = "";
          }
          session = str(p.id);
          cwd = str(p.cwd);
          model = str(p.model);
          if (p.forked_from_id || p.source?.subagent?.thread_spawn)
            cutoff = Date.parse(p.timestamp) || time;
          continue;
        }
        if (!session) continue;
        if (v.type === "turn_context") {
          model = str(p.model) || model;
          if (turn !== str(p.turn_id)) {
            pending = [];
            previous = undefined;
          }
          turn = str(p.turn_id);
          continue;
        }
        if (v.type === "event_msg" && p?.type === "thread_settings_applied") {
          model = str(p.thread_settings?.model) || model;
          continue;
        }
        if (!Number.isFinite(time)) continue;
        const at = new Date(time).toISOString();
        if (v.type === "token_usage_record") {
          const value = units(p.usage, agent);
          if (value && time >= cutoff) {
            model = str(p.model) || model;
            const id = str(p.response_id) || session + ":" + at;
            if (responses.has(id)) continue;
            responses.add(id);
            if (!previous || !equal(previous, value)) {
              emit(at, id, value, turn || id);
              pending.push(value);
            }
            previous = undefined;
          }
          continue;
        }
        if (v.type !== "event_msg" || p?.type !== "token_count" || !p.info)
          continue;
        const info = p.info;
        model =
          str(info.model) || str(info.model_name) || str(p.model) || model;
        const next = units(info.total_token_usage, agent);
        const last = units(info.last_token_usage, agent);
        let delta = last;
        if (next) {
          delta = { ...next };
          if (total) {
            for (const k of Object.keys(next) as (keyof Units)[]) {
              delta[k] = Math.max(0, next[k] - total[k]);
              next[k] = Math.max(next[k], total[k]);
            }
          } else if (cutoff && time >= cutoff) delta = last;
          total = next;
        }
        if (time < cutoff) continue;
        if (!delta) {
          data.bad++;
          continue;
        }
        if (!Object.values(delta).some(Boolean)) continue;
        previous = undefined;
        const match = pending.findIndex((u) => equal(u, delta!));
        if (match !== -1) {
          pending.splice(match, 1);
          continue;
        }
        // Several recorded responses may share one cumulative update.
        if (next && pending.length) {
          const remaining = { ...delta };
          for (const u of pending) for (const k of fields) remaining[k] -= u[k];
          if (fields.every((k) => !remaining[k])) {
            pending = [];
            continue;
          }
          if (last && equal(remaining, last)) delta = last;
        }
        pending = [];
        previous = delta;
        const id =
          session +
          ":" +
          (next ? JSON.stringify(next) : at + JSON.stringify(delta));
        emit(at, id, delta, turn || id);
      } catch {
        data.bad++;
      }
    }
  } finally {
    lines.close();
    source.destroy();
    input.destroy();
  }
  return data;
}

export async function scanUsageLogs() {
  const rows = new Map<string, Sample>();
  const seen = new Set<string>();
  let bad = 0,
    files = 0;
  async function visit(dir: string, agent: Agent, depth: number) {
    if (!isAbsolute(dir) || dir.startsWith("\\\\")) return;
    try {
      const stat = await lstat(dir);
      if (!stat.isDirectory() || stat.isSymbolicLink()) return;
      for (const file of await readdir(dir, { withFileTypes: true })) {
        const path = join(dir, file.name);
        if (file.isDirectory() && depth > 0) {
          await visit(path, agent, depth - 1);
          continue;
        }
        if (
          !file.isFile() ||
          !(
            agent === "codex" ? /^rollout-.*\.jsonl(?:\.zst)?$/ : /\.jsonl$/
          ).test(file.name)
        )
          continue;
        try {
          const info = await lstat(path);
          if (!info.isFile() || info.isSymbolicLink()) continue;
          const stamp = info.size + "/" + info.mtimeMs + "/" + info.ino;
          let data = cache.get(path);
          if (data?.stamp !== stamp) {
            data = await readLog(path, agent, stamp);
            cache.set(path, data);
          }
          seen.add(path);
          files++;
          bad += data.bad;
          for (const row of data.rows) {
            const existing = rows.get(row.id);
            if (existing && agent === "claude") {
              // Streaming fragments and copied histories can arrive out of order.
              const merged = { ...existing.units };
              for (const k of Object.keys(merged) as (keyof Units)[])
                merged[k] = Math.max(merged[k], row.units[k]);
              rows.set(row.id, { ...existing, units: merged });
            } else rows.set(row.id, row);
          }
        } catch {
          bad++;
        }
      }
    } catch (error) {
      if ((error as NodeJS.ErrnoException).code !== "ENOENT") bad++;
    }
  }
  const home = process.env.USERPROFILE || homedir();
  const codex = process.env.CODEX_HOME || join(home, ".codex");
  const claude = process.env.CLAUDE_CONFIG_DIR || join(home, ".claude");
  for (const [base, agent] of [
    [codex, "codex"],
    [claude, "claude"],
  ] as const) {
    if (!isAbsolute(base) || base.startsWith("\\\\")) continue;
    try {
      if ((await lstat(base)).isSymbolicLink()) continue;
    } catch (error) {
      if ((error as NodeJS.ErrnoException).code !== "ENOENT") bad++;
      continue;
    }
    if (agent === "codex") {
      await visit(join(base, "sessions"), agent, 3);
      await visit(join(base, "archived_sessions"), agent, 3);
    } else await visit(join(base, "projects"), agent, 3);
  }
  for (const path of cache.keys()) if (!seen.has(path)) cache.delete(path);
  return { rows: [...rows.values()], files, bad };
}
