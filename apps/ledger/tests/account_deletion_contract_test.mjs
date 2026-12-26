import assert from 'node:assert/strict';
import test from 'node:test';
import { accountDeletionRequest, intent } from './account_deletion_contract.mjs';
const NOW = 1798336800000, POLICY = 'test-retention-paper-1';
const consent = { intent, policy_version: POLICY };
const A = 'a'.repeat(32), B = 'b'.repeat(32), RECREATED_A = 'c'.repeat(32);
function fixture() {
  const rows = new Map(), writes = [], books = new Map([[A, 'synthetic A'],[B, 'synthetic B']]);
  let loseNextReply = false, foreignReceipt = false;
  const handler = accountDeletionRequest({ policyVersion: POLICY, now: () => NOW,
    verifyRecentActor: async proof => {
      const fresh = generation => ({ generation, scope:'regular_account', state:'active', reauthenticatedAt:NOW-1000 });
      if (proof === 'A') return fresh(A);
      if (proof === 'B') return fresh(B);
      if (proof === 'recreated A') return fresh(RECREATED_A);
      if (proof === 'stale') return { ...fresh(A), reauthenticatedAt:NOW-300001 };
      if (proof === 'future') return { ...fresh(A), reauthenticatedAt:NOW+1 };
      if (proof === 'demo') return { ...fresh(A), scope:'demo' };
      if (proof === 'fenced') return { ...fresh(A), state:'pending_deletion' };
      if (proof === 'bad generation') return { ...fresh(A), generation:'A' };
      if (proof === 'unreachable') throw Error('private diagnostic should not leak');
      return null;
    },
    enqueueOnce: async request => {
      writes.push(request);
      if (foreignReceipt) return {id:'private-foreign-receipt',state:'pending_review',generation:B};
      if (!rows.has(request.generation)) rows.set(request.generation,{id:'opaque-request-'+(rows.size+1),state:'pending_review',generation:request.generation});
      if (loseNextReply) { loseNextReply=false; throw Error('simulated lost ack'); }
      return rows.get(request.generation);
    },
  });
  return {handler,rows,writes,books,loseNextReply:()=>{loseNextReply=true;},foreignReceipt:()=>{foreignReceipt=true;}};
}
test('disabled, invalid identity, stale auth, guest, fenced and forged requests cannot enqueue', async()=>{
  assert.equal((await accountDeletionRequest()({authProof:'A',body:consent})).status,503);
  const {handler,rows,writes}=fixture();
  for(const [proof,body,status] of [['',consent,401],['forged',consent,401],['bad generation',consent,401],['stale',consent,403],['future',consent,403],['demo',consent,403],['fenced',consent,403],['A',{...consent,generation:B},400],['A',{...consent,policy_version:'old'},409],['A',{...consent,intent:'delete'},400]])
    assert.equal((await handler({authProof:proof,body})).status,status);
  assert.deepEqual(await handler({authProof:'unreachable',body:consent}),{status:503,body:{error:'unable_to_verify_account'}});
  assert.equal(rows.size,0);assert.equal(writes.length,0);
});
test('one durable pending request per immutable generation, recreated provider ID cannot inherit prior receipt', async()=>{
  const {handler,rows,writes,books}=fixture();
  const [a,retry,b,recreated]=await Promise.all(['A','A','B','recreated A'].map(authProof=>handler({authProof,body:consent})));
  assert.equal(a.status,202);assert.deepEqual(retry,a);assert.equal(b.status,202);assert.equal(recreated.status,202);
  assert.equal(new Set([a.body.request_id,b.body.request_id,recreated.body.request_id]).size,3);
  assert.equal(rows.size,3);assert.equal(a.body.state,'pending_review');assert.deepEqual([...books.values()],['synthetic A','synthetic B']);
  for(const request of writes)assert.deepEqual(Object.keys(request).sort(),['generation','policyVersion','requestedAt']);
  assert.deepEqual(Object.keys(a.body).sort(),['request_id','state']);
});
test('lost acknowledgement never claims erasure and exact retry returns prior pending receipt',async()=>{
 const {handler,rows,loseNextReply}=fixture();loseNextReply();const request={authProof:'A',body:consent};
 assert.deepEqual(await handler(request),{status:503,body:{error:'unable_to_confirm_request'}});assert.equal(rows.size,1);
 assert.deepEqual(await handler(request),{status:202,body:{request_id:rows.get(A).id,state:'pending_review'}});assert.equal(rows.size,1);
});
test('mismatched repository receipt cannot leak another generation request ID',async()=>{
 const {handler,foreignReceipt}=fixture();foreignReceipt();assert.deepEqual(await handler({authProof:'A',body:consent}),{status:503,body:{error:'unable_to_confirm_request'}});
});
