// Simulated app-server only. No shell, network or external agent.
import { createInterface } from "node:readline";
import assert from "node:assert/strict";
const reply = (x) => process.stdout.write(JSON.stringify(x) + "\n");
const [mode, fault] = process.argv.slice(2);
const plan = mode === "read-only";
const full = mode === "full-access";
const threadId = "session",
  turnId = "turn";
for await (const line of createInterface({ input: process.stdin })) {
  const { method, id, params, result } = JSON.parse(line);
  if (method === "initialize") {
    assert.equal(params.capabilities.experimentalApi, true);
    reply({ id, result: { userAgent: "fixture" } });
  } else if (method?.startsWith("thread/")) {
    if (fault === "schedule") {
      assert.equal(params.config.features.multi_agent,false);
      assert.equal(params.config.web_search,"live");
      assert.match(params.developerInstructions,/C:\/Reference/);
    }
    assert.equal(method, plan ? "thread/start" : "thread/resume");
    if (!plan) assert.equal(params.threadId, threadId);
    assert.equal(
      params.sandbox,
      plan ? "read-only" : full ? "danger-full-access" : "workspace-write",
    );
    assert.equal(params.approvalPolicy, plan || full ? "never" : "on-request");
    assert.equal(
      params.approvalsReviewer,
      mode === "auto-review" ? "auto_review" : "user",
    );
    assert.equal(params.serviceTier, plan ? "priority" : "default");
    reply({
      id,
      result: {
        thread: { id: threadId },
        model: "fixture",
        sandbox: {
          type:
            fault === "permission"
              ? "workspaceWrite"
              : plan
                ? "readOnly"
                : full
                  ? "dangerFullAccess"
                  : "workspaceWrite",
        },
        approvalPolicy: params.approvalPolicy,
        approvalsReviewer:
          fault === "review" ? "user" : params.approvalsReviewer,
        serviceTier: fault === "tier" ? null : params.serviceTier,
      },
    });
  } else if (method === "turn/start") {
    if(fault === "schedule") {
      assert.equal(params.sandboxPolicy.networkAccess,true);
      assert.equal(params.sandboxPolicy.type,"workspaceWrite");
      assert.deepEqual(params.sandboxPolicy.writableRoots,[]);
    }
    if (plan)
      assert.match(
        params.collaborationMode.settings.developer_instructions,
        /ask questions in your chat reply/,
      );
    assert.equal(params.effort, "xhigh");
    assert.equal(params.serviceTierForTurn, plan ? "priority" : "default");
    assert.deepEqual(params.collaborationMode, {
      mode: plan ? "plan" : "default",
      settings: {
        model: "fixture",
        reasoning_effort: "xhigh",
        developer_instructions: plan
          ? params.collaborationMode.settings.developer_instructions
          : null,
      },
    });
    reply({ id, result: { turn: { id: turnId } } });
    const item = { type: plan ? "plan" : "agentMessage", id: "a", text: "one" };
    reply({
      method: "item/" + item.type + "/delta",
      params: { threadId, turnId, itemId: item.id, delta: item.text },
    });
    reply({ method: "item/completed", params: { threadId, turnId, item } });
    reply({
      method: "item/commandExecution/requestApproval",
      id: 91,
      params: { threadId, turnId, command: "sample" },
    });
  } else if (id === 91) {
    assert.equal(result.decision, plan ? "decline" : "accept");
    reply({
      method: "turn/completed",
      params: { threadId, turn: { id: turnId, status: "completed" } },
    });
  }
}
