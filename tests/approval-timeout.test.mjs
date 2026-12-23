import { test } from 'node:test';
import assert from 'node:assert/strict';
import { setTimeout as wait } from 'node:timers/promises';
import { existsSync } from 'node:fs';
import { join } from 'node:path';
import { start, temp } from './fixtures/service.mjs';

test('T05 real 120s approval expiry, late allow and cancellation acknowledgement', { timeout: 165000 }, async t => {
  const { api, until } = await start(t, temp(t));
  const { project } = await api('projects', { trusted: true, version: 0 });
  const pending = async goal => {
    const { task } = await api('projects/'+project.id+'/tasks', { goal, mode:'copy',version:project.version });
    await api('tasks/'+task.id+'/runs', { version:task.version });
    return until(task.id,'waiting_approval');
  };
  const a = await pending('expire');
  const b = await pending('cancel');
  const stopped = await api('runs/'+b.runs[0].id+'/interrupt',{ taskId:b.id,version:b.version });
  assert.equal(stopped.task.status, 'stopping');
  await until(b.id,'cancelled');
  const approval = a.approvals[0];
  assert.ok(approval.expires - Date.now() > 100000);
  await wait(approval.expires - Date.now() + 200);
  const ended = await until(a.id,'needs_review');
  assert.equal(ended.approvals[0].decision,'expired');
  const error = await api('approvals/'+approval.id+'/decision', {runId:approval.runId,taskId:a.id, native:approval.native, decision:'allow',version:ended.version},400);
  assert.equal(error.code,'STALE_APPROVAL');
  for (const task of [a,b]) assert.equal(existsSync(join(task.worktree, 'messages.md')),false);
});
