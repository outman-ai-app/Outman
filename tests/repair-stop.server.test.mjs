import test from "node:test";
import assert from "node:assert/strict";
import { writeFileSync, existsSync } from "node:fs";
import { join } from "node:path";
import { start, temp } from "./fixtures/service.mjs";

for (const mode of ["copy", "billing"])
  test(
    "T15 " +
      mode +
      " stops at " +
      (mode === "copy"
        ? "permission refusal"
        : "unchanged failure before the configured limit"),
    async (t) => {
      const { api, until } = await start(t, temp(t));
      const { project } = await api("projects", { version: 0, trusted: true });
      const { task } = await api("projects/" + project.id + "/tasks", {
        version: project.version,
        mode,
        goal: "保留原始检查",
      });
      const path = "tasks/" + task.id + "/";
      const configured = await api(path + "settings", {
        version: task.version,
        autoRepair: 5,
        confirmed: true,
        checkIds: ["node-test"],
      });
      writeFileSync(
        join(task.worktree, "extra.test.mjs"),
        "throw Error('independent failure')",
      );
      await api(path + "runs", { version: configured.task.version });
      if (mode === "copy") {
        const pending = await until(task.id, "waiting_approval");
        const req = pending.approvals[0];
        await api("approvals/" + req.id + "/decision", {
          decision: "deny",
          native: req.native,
          runId: req.runId,
          taskId: task.id,
          version: pending.version,
        });
      }
      const state = await until(
        task.id,
        "check_failed",
        "waiting_approval",
        "budget_blocked",
        "failed",
      );
      assert.equal(state.status, "check_failed");
      assert.equal(state.autoRepair, 5);
      for (const report of state.reports)
        assert.match(report.checks[0].output, /independent failure/);
      const { markdown } = await api(path + "export");
      if (mode === "copy") {
        assert.equal(state.runs.length, 1);
        assert.equal(state.approvals.length, 1);
        assert.equal(state.reports[0].repairStop, "permission");
        assert.match(markdown, /自动返工已停止 · 权限受限/);
        assert.ok(!existsSync(join(task.worktree, "messages.md")));
      } else {
        assert.equal(state.runs.length, 3);
        assert.equal(state.reports.length, 3);
        const [original, changed, repeat] = state.reports;
        assert.notEqual(original.snapshotId, changed.snapshotId);
        assert.equal(changed.snapshotId, repeat.snapshotId);
        assert.equal(repeat.repairStop, "unchanged");
        assert.match(markdown, /自动返工已停止 · 快照未变化/);
        assert.equal((await api("usage")).micros, 900000);
      }
    },
  );
