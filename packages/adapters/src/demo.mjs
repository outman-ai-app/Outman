import { writeFileSync, lstatSync, existsSync, readFileSync } from "node:fs";
import { setTimeout as delay } from "node:timers/promises";
const mode = process.argv[2];
function write(file, text) {
  if (
    existsSync(file) &&
    (!lstatSync(file).isFile() || lstatSync(file).nlink !== 1)
  )
    throw Error("Unsafe file");
  writeFileSync(file, text);
}
function say(text) {
  console.log(JSON.stringify({ type: "message", text }));
}
say("离线演示 · " + mode);
await delay(180);
if (mode === "copy")
  write("messages.md", "# 欢迎使用\n\nWelcome to your workspace.\n");
else {
  if (mode !== "repair")
    write(
      "billing.test.mjs",
      "import test from 'node:test'\nimport assert from 'node:assert/strict'\nimport {cost} from './billing.mjs'\ntest('billing',()=>{assert.equal(cost('Google AI Overview',3,2),7);assert.equal(cost('Perplexity',3,2),7);assert.equal(cost('other',3,2),16)})\n",
    );
  write(
    "billing.mjs",
    "export const cost=(channel,input,output)=>['Google AI Overview','Perplexity'].includes(channel)?7:input*2" +
      (mode === "repair" ? "+output*5" : "") +
      "\n",
  );
}
say("文件已写入任务目录");
if (mode !== "copy")
  say("```js\n" + readFileSync("billing.mjs", "utf8") + "```");
