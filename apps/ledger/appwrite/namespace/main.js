// No SDK, external packages, database scopes, local files or logs. Derive only
// the authenticated caller's stable namespace; account IDs/book names aren't secrets.
import { createHmac } from 'node:crypto';

export default async function namespace({ req, res }) {
  const jwt = req.headers['x-appwrite-user-jwt'];
  const secret = process.env.LEDGER_NAMESPACE_SECRET;
  if (!jwt) return res.json({error:'auth_required'},401);
  if (!secret || !/^[0-9a-f]{64}$/.test(secret)) return res.json({error:'not_configured'},503);
  // Confirm the session with Appwrite itself. Do not trust a user id in the
  // request, JWT payload, request body, or any caller-supplied header.
  const endpoint = 'https://fra.cloud.appwrite.io/v1/account';
  const self = await fetch(endpoint,{headers:{'X-Appwrite-Project':'6b2eb951002b271cdaaa','X-Appwrite-JWT':jwt},redirect:'error',signal:AbortSignal.timeout(6000)});
  if (!self.ok) return res.json({error:'auth_required'},401);
  const account = await self.json();
  if (typeof account.$id !== 'string' || !account.$id) return res.json({error:'auth_required'},401);
  const value = createHmac('sha256',Buffer.from(secret,'hex')).update('ledger-namespace-v1:'+account.$id).digest('hex');
  return res.json({namespace:value},200,{'Cache-Control':'no-store'});
}
