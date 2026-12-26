// Disabled, undispatched contract for an authenticated account deletion request.
// This module has no Appwrite/API client, provider keys, user-deletion method,
// table names or deployment entry point.
export const intent = 'request_account_deletion';
const RECENT_MS = 5 * 60 * 1000;
const result = (status, body) => ({ status, body });
const fail = (status, error) => result(status, { error });

export function accountDeletionRequest({ policyVersion = '', verifyRecentActor, enqueueOnce, now = Date.now } = {}) {
  const available = !!policyVersion && typeof verifyRecentActor === 'function' && typeof enqueueOnce === 'function';
  return async function submit({ authProof, body } = {}) {
    if (!available) return fail(503, 'account_deletion_unavailable');
    if (!body || typeof body !== 'object' || Array.isArray(body) ||
        Object.keys(body).sort().join(',') !== 'intent,policy_version' ||
        body.intent !== intent)
      return fail(400, 'explicit_confirmation_required');
    if (body.policy_version !== policyVersion) return fail(409, 'review_latest_policy');
    if (typeof authProof !== 'string' || !authProof || authProof.length > 8192)
      return fail(401, 'authentication_required');
    let actor;
    try {
      // The future server adapter must corroborate subject and recent
      // interactive reauthentication, not merely decode a client-supplied JWT.
      actor = await verifyRecentActor(authProof);
    } catch {
      return fail(503, 'unable_to_verify_account');
    }
    const requestedAt = now();
    if (!actor || typeof actor.accountId !== 'string' || !actor.accountId || actor.accountId.length > 128)
      return fail(401, 'authentication_required');
    if (!Number.isSafeInteger(requestedAt) || !Number.isSafeInteger(actor.reauthenticatedAt) ||
        actor.reauthenticatedAt > requestedAt || requestedAt - actor.reauthenticatedAt > RECENT_MS)
      return fail(403, 'recent_reauthentication_required');
    try {
      // The repository must atomically create or replay this account's pending
      // request, including when a previous response was lost. Never pass any
      // password, JWT, book contents, email, or request-body identity to it.
      const receipt = await enqueueOnce({ accountId: actor.accountId, policyVersion, requestedAt });
      if (!receipt || typeof receipt.id !== 'string' || !/^[a-zA-Z0-9_-]{1,128}$/.test(receipt.id) ||
          receipt.state !== 'pending_review')
        return fail(503, 'unable_to_confirm_request');
      return result(202, { request_id: receipt.id, state: 'pending_review' });
    } catch {
      // The previous write may have succeeded. Retrying must return the same
      // request instead of creating or claiming a second one.
      return fail(503, 'unable_to_confirm_request');
    }
  };
}
