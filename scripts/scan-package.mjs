import { readdirSync, readFileSync, statSync } from "node:fs";
import { join, relative } from "node:path";
import assert from "node:assert/strict";
// Match populated credentials, not environment-variable references or a header prefix.
const secret =
  /(?:\bsk-(?:proj-|ant-)?[a-zA-Z0-9_-]{20,}|\bBearer\s+[a-zA-Z0-9._~+/=-]{24,}|\b(?:OPENAI_API_KEY|ANTHROPIC_API_KEY|apiKey)["']?\s*[:=]\s*["'][a-zA-Z0-9._~+/=-]{12,}["']|-----BEGIN (?:RSA |EC )?PRIVATE KEY-----)/i;
assert.ok(secret.test("Bearer " + "a".repeat(64)));
assert.ok(secret.test("sk-" + "a".repeat(32)));
assert.ok(secret.test('OPENAI_API_KEY="' + "A".repeat(24) + '"'));
assert.ok(!secret.test("Authorization: Bearer "));
const root = process.argv[2];
let count = 0;
for (const file of readdirSync(root, { recursive: true })) {
  const full = join(root, file);
  if (!statSync(full).isFile()) continue;
  assert.doesNotMatch(
    file,
    /(^|[\\/])(?:\.env.*|\.git|tests|fixtures|.*\.(?:sqlite.*|db|log|pem|key|pdb|obj))$/i,
  );
  assert.doesNotMatch(
    file,
    /(?:electron|webview2|libcef|chrome_elf|flutter|Qt[56]|tauri)/i,
  );
  const bytes = readFileSync(full);
  for (let i = 0; i < bytes.length; i += 65536) {
    const part = bytes.subarray(i, i + 65536 + 1024);
    for (const s of [
      part.toString("latin1"),
      part.toString("utf16le"),
      Buffer.from(part.subarray(1)).toString("utf16le"),
    ])
      if (secret.test(s))
        throw Error("Possible credential in " + relative(root, full));
  }
  count++;
}
console.log(
  count + " files scanned, including executable and binary resources",
);
