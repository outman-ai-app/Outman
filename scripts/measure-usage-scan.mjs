import { mkdtemp, mkdir, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { performance } from "node:perf_hooks";

const fileCount = Number(process.argv[2] ?? 40);
const rowsPerFile = Number(process.argv[3] ?? 500);
if (
  !Number.isInteger(fileCount) ||
  fileCount < 1 ||
  fileCount > 500 ||
  !Number.isInteger(rowsPerFile) ||
  rowsPerFile < 1 ||
  rowsPerFile > 10000
)
  throw new Error("Use 1–500 files and 1–10,000 rows per file");

const profile = await mkdtemp(join(tmpdir(), "outman-usage-perf-"));
process.env.CODEX_HOME = join(profile, "codex");
process.env.CLAUDE_CONFIG_DIR = join(profile, "claude");
const logs = join(process.env.CODEX_HOME, "sessions", "2027", "01", "01");
await mkdir(logs, { recursive: true });
await mkdir(process.env.CLAUDE_CONFIG_DIR, { recursive: true });

try {
  for (let f = 0; f < fileCount; f++) {
    const session = `session-${f}`;
    const lines = [
      JSON.stringify({
        type: "session_meta",
        timestamp: "2027-01-01T00:00:00.000Z",
        payload: { id: session, cwd: join(profile, `project-${f}`) },
      }),
    ];
    for (let i = 1; i <= rowsPerFile; i++)
      lines.push(
        JSON.stringify({
          type: "event_msg",
          timestamp: new Date(1735689600000 + i * 1000).toISOString(),
          payload: {
            type: "token_count",
            info: {
              model: "synthetic-performance-model",
              total_token_usage: {
                input_tokens: i * 3,
                output_tokens: i,
                cached_input_tokens: i,
              },
            },
          },
        }),
      );
    await writeFile(join(logs, `rollout-${f}.jsonl`), lines.join("\n") + "\n");
  }

  const { scanUsageLogs } = await import("../packages/core/src/usage-logs.ts");
  const run = async () => {
    const start = performance.now();
    const result = await scanUsageLogs();
    return { result, elapsedMs: performance.now() - start };
  };
  const first = await run();
  const firstRss = process.memoryUsage().rss / 1024 / 1024;
  const cached = await run();
  const cachedRss = process.memoryUsage().rss / 1024 / 1024;
  const expected = fileCount * rowsPerFile;
  if (first.result.files !== fileCount || first.result.rows.length !== expected)
    throw new Error(
      `Unexpected scan result, files=${first.result.files} rows=${first.result.rows.length} expected=${expected}`,
    );
  console.log(
    JSON.stringify({
      syntheticFiles: fileCount,
      recordsPerFile: rowsPerFile,
      totalRecords: expected,
      firstScanMs: Math.round(first.elapsedMs),
      cachedScanMs: Math.round(cached.elapsedMs),
      rssAfterFirstScanMB: Math.round(firstRss * 10) / 10,
      rssAfterCachedScanMB: Math.round(cachedRss * 10) / 10,
      badRows: first.result.bad,
    }, null, 2),
  );
} finally {
  await rm(profile, { recursive: true, force: true });
}
