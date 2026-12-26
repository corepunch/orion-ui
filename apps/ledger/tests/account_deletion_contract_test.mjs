import assert from 'node:assert/strict';
import test from 'node:test';
import { accountDeletionRequest, intent } from '../appwrite/account-deletion/contract.mjs';

const NOW = 1798336800000;
const POLICY = 'test-retention-paper-1';
const consent = { intent, policy_version: POLICY };

function fixture() {
  const rows = new Map(), writes = [];
  const books = new Map([['A', 'synthetic account A book'], ['B', 'synthetic account B book']]);
  let loseNextReply = false;
  const handler = accountDeletionRequest({
    policyVersion: POLICY,
    now: () => NOW,
    verifyRecentActor: async (proof) => {
      if (proof === 'test-A-fresh') return { accountId: 'A', reauthenticatedAt: NOW - 4000 };
      if (proof === 'test-B-fresh') return { accountId: 'B', reauthenticatedAt: NOW - 1000 };
      if (proof === 'test-A-stale') return { accountId: 'A', reauthenticatedAt: NOW - 300001 };
      if (proof === 'test-A-future') return { accountId: 'A', reauthenticatedAt: NOW + 1 };
      if (proof === 'test-provider-unreachable') throw Error('private diagnostic should not leak');
      return null;
    },
    enqueueOnce: async (request) => {
      writes.push(request);
      if (!rows.has(request.accountId))
        rows.set(request.accountId, { id: 'opaque-request-' + (rows.size + 1), state: 'pending_review' });
      if (loseNextReply) { loseNextReply = false; throw Error('simulated response lost after durable write'); }
      return rows.get(request.accountId);
    },
  });
  return { handler, rows, writes, books, loseNextReply: () => { loseNextReply = true; } };
}

test('disabled by default and rejects missing, stale, future, or mismatched authorization before writing', async () => {
  const disabled = accountDeletionRequest();
  assert.equal((await disabled({ authProof: 'test-A-fresh', body: consent })).status, 503);
  const { handler, rows } = fixture();
  for (const [proof, body, expected] of [
    ['', consent, 401], ['forged', consent, 401], ['test-A-stale', consent, 403],
    ['test-A-future', consent, 403], ['test-A-fresh', { ...consent, accountId: 'B' }, 400],
    ['test-A-fresh', { ...consent, policy_version: 'previous-review' }, 409],
    ['test-A-fresh', { ...consent, intent: 'delete' }, 400],
  ]) assert.equal((await handler({ authProof: proof, body })).status, expected);
  assert.deepEqual(await handler({ authProof: 'test-provider-unreachable', body: consent }),
    { status: 503, body: { error: 'unable_to_verify_account' } });
  assert.equal(rows.size, 0);
});

test('one separate pending receipt per verified account, with no deletion or data sharing', async () => {
  const { handler, rows, writes, books } = fixture();
  const [a, retry, b] = await Promise.all(['A', 'A', 'B'].map(account =>
    handler({ authProof: 'test-' + account + '-fresh', body: consent })));
  assert.equal(a.status, 202);
  assert.deepEqual(retry, a);
  assert.equal(b.status, 202);
  assert.notEqual(a.body.request_id, b.body.request_id);
  assert.equal(a.body.state, 'pending_review');
  assert.equal(rows.size, 2);
  assert.deepEqual([...books.values()], ['synthetic account A book', 'synthetic account B book']);
  for (const request of writes) assert.deepEqual(Object.keys(request).sort(), ['accountId', 'policyVersion', 'requestedAt']);
  assert.deepEqual(Object.keys(a.body).sort(), ['request_id', 'state']);
});

test('ambiguous acknowledgement is not reported as deletion and retry reuses persisted receipt', async () => {
  const { handler, rows, loseNextReply } = fixture();
  loseNextReply();
  const request = { authProof: 'test-A-fresh', body: consent };
  assert.deepEqual(await handler(request), { status: 503, body: { error: 'unable_to_confirm_request' } });
  assert.equal(rows.size, 1);
  assert.deepEqual(await handler(request), { status: 202, body: { request_id: rows.get('A').id, state: 'pending_review' } });
  assert.equal(rows.size, 1);
});
