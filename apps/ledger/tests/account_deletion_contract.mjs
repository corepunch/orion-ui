// Disabled, undispatched test-only request boundary. No provider, storage,
// deletion, production dispatch, credentials or account administration.
export const intent = 'request_account_deletion';
const RECENT_MS = 5 * 60 * 1000;
const result = (status, body) => ({ status, body });
const fail = (status, error) => result(status, { error });
const validGeneration = (s) => typeof s === 'string' && /^[a-f0-9]{32}$/.test(s);
export function accountDeletionRequest({ policyVersion = '', verifyRecentActor, enqueueOnce, now = Date.now } = {}) {
  const available = !!policyVersion && typeof verifyRecentActor === 'function' && typeof enqueueOnce === 'function';
  return async function submit({ authProof, body } = {}) {
    if (!available) return fail(503, 'account_deletion_unavailable');
    if (!body || typeof body !== 'object' || Array.isArray(body) ||
        Object.keys(body).sort().join(',') !== 'intent,policy_version' || body.intent !== intent)
      return fail(400, 'explicit_confirmation_required');
    if (body.policy_version !== policyVersion) return fail(409, 'review_latest_policy');
    if (typeof authProof !== 'string' || !authProof || authProof.length > 8192)
      return fail(401, 'authentication_required');
    let actor;
    try { actor = await verifyRecentActor(authProof); }
    catch { return fail(503, 'unable_to_verify_account'); }
    // The future verifier must resolve the provider account creation identity
    // to the active immutable generation; caller-supplied identities are never
    // accepted. Demo and retained/disabled generations are excluded.
    if (!actor || !validGeneration(actor.generation)) return fail(401, 'authentication_required');
    if (actor.scope !== 'regular_account' || actor.state !== 'active')
      return fail(403, 'account_deletion_not_available_for_actor');
    const requestedAt = now();
    if (!Number.isSafeInteger(requestedAt) || !Number.isSafeInteger(actor.reauthenticatedAt) ||
        actor.reauthenticatedAt > requestedAt || requestedAt - actor.reauthenticatedAt > RECENT_MS)
      return fail(403, 'recent_reauthentication_required');
    try {
      // Repository must atomically create or replay this generation's exact
      // pending request; never store the JWT, password, email, book contents or
      // caller-supplied identity. Verify returned generation, never disclose it.
      const receipt = await enqueueOnce({ generation: actor.generation, policyVersion, requestedAt });
      if (!receipt || receipt.generation !== actor.generation || typeof receipt.id !== 'string' ||
          !/^[a-zA-Z0-9_-]{1,128}$/.test(receipt.id) || receipt.state !== 'pending_review')
        return fail(503, 'unable_to_confirm_request');
      return result(202, { request_id: receipt.id, state: 'pending_review' });
    } catch { return fail(503, 'unable_to_confirm_request'); }
  };
}
