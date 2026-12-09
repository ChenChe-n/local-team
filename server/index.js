const crypto = require('node:crypto');
const fs = require('node:fs');
const https = require('node:https');
const net = require('node:net');
const { URL } = require('node:url');

const PORT = Number(process.env.PORT || 8443);
const HOST = process.env.HOST || '0.0.0.0';
const HEARTBEAT_TIMEOUT_MS = 20_000;
const MAX_BODY_BYTES = 256 * 1024;
const MAX_FRIENDS = 10_000;
const MAX_IPS = 256;
const accounts = new Map();

function json(response, status, body) {
  const bytes = Buffer.from(JSON.stringify(body));
  response.writeHead(status, {
    'content-type': 'application/json; charset=utf-8',
    'content-length': bytes.length,
    'cache-control': 'no-store',
    'x-content-type-options': 'nosniff',
  });
  response.end(bytes);
}

function requestBody(request) {
  return new Promise((resolve, reject) => {
    let size = 0;
    const chunks = [];
    request.on('data', (chunk) => {
      size += chunk.length;
      if (size > MAX_BODY_BYTES) {
        reject(Object.assign(new Error('request too large'), { status: 413 }));
        request.destroy();
        return;
      }
      chunks.push(chunk);
    });
    request.on('end', () => {
      try {
        resolve(JSON.parse(Buffer.concat(chunks).toString('utf8')));
      } catch {
        reject(Object.assign(new Error('invalid JSON'), { status: 400 }));
      }
    });
    request.on('error', reject);
  });
}

function strictBase64(value, label, limit) {
  if (typeof value !== 'string' || value.length === 0 || value.length > limit ||
      !/^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$/.test(value)) {
    throw Object.assign(new Error(`invalid ${label}`), { status: 400 });
  }
  return Buffer.from(value, 'base64');
}

function verifyEnvelope(envelope, routeId) {
  if (!envelope || typeof envelope !== 'object') {
    throw Object.assign(new Error('invalid request'), { status: 400 });
  }
  const publicDer = strictBase64(envelope.publicKey, 'public key', 4096);
  const payloadBytes = strictBase64(envelope.payload, 'payload', MAX_BODY_BYTES);
  const signature = strictBase64(envelope.signature, 'signature', 2048);
  let publicKey;
  let payload;
  try {
    publicKey = crypto.createPublicKey({ key: publicDer, format: 'der', type: 'spki' });
    payload = JSON.parse(payloadBytes.toString('utf8'));
  } catch {
    throw Object.assign(new Error('invalid identity'), { status: 400 });
  }
  if (publicKey.asymmetricKeyType !== 'rsa' || publicKey.asymmetricKeyDetails?.modulusLength !== 4096) {
    throw Object.assign(new Error('RSA-4096 required'), { status: 400 });
  }
  const accountId = crypto.createHash('sha256').update(publicDer).digest('base64');
  if (envelope.id !== accountId || payload.accountId !== accountId ||
      (routeId !== undefined && routeId !== accountId)) {
    throw Object.assign(new Error('account ID mismatch'), { status: 403 });
  }
  if (!Number.isSafeInteger(payload.timestamp) || Math.abs(Date.now() - payload.timestamp) > 60_000) {
    throw Object.assign(new Error('request expired'), { status: 401 });
  }
  const valid = crypto.verify('sha256', payloadBytes, {
    key: publicKey,
    padding: crypto.constants.RSA_PKCS1_PSS_PADDING,
    saltLength: 32,
  }, signature);
  if (!valid) throw Object.assign(new Error('invalid signature'), { status: 401 });
  return { accountId, payload };
}

function normalizeIp(value) {
  if (typeof value !== 'string' || value.length > 64) return null;
  const withoutZone = value.split('%', 1)[0];
  if (net.isIP(withoutZone) === 0) return null;
  if (withoutZone.startsWith('::ffff:')) return withoutZone.slice(7);
  return withoutZone;
}

function readList(value, limit, label, mapper) {
  if (!Array.isArray(value) || value.length > limit) {
    throw Object.assign(new Error(`invalid ${label}`), { status: 400 });
  }
  const result = new Set();
  for (const item of value) {
    const normalized = mapper(item);
    if (!normalized) throw Object.assign(new Error(`invalid ${label}`), { status: 400 });
    result.add(normalized);
  }
  return result;
}

function observedAddress(request) {
  const address = normalizeIp(request.socket.remoteAddress || '');
  return address && address !== '127.0.0.1' && address !== '::1' ? address : null;
}

function touchObservedIp(account, request) {
  account.observedIp = observedAddress(request);
}

function allAddresses(account) {
  return [...new Set([...account.ips, ...(account.observedIp ? [account.observedIp] : [])])].sort((left, right) => net.isIP(right) - net.isIP(left) || left.localeCompare(right));
}

function peerSnapshot(accountId) {
  const account = accounts.get(accountId);
  if (!account) return [];
  const now = Date.now();
  const peers = [];
  for (const [peerId, peer] of accounts) {
    if (peerId === accountId || now - peer.lastPulse > HEARTBEAT_TIMEOUT_MS) continue;
    if (!account.friends.has(peerId) && !peer.friends.has(accountId)) continue;
    peers.push({ id: peerId, ips: allAddresses(peer) });
  }
  peers.sort((left, right) => left.id.localeCompare(right.id));
  return peers;
}

function handleSet(request, response, routeId, payload) {
  let account = accounts.get(routeId);
  if (!account) {
    account = { friends: new Set(), ips: new Set(), observedIp: null, lastPulse: 0 };
    accounts.set(routeId, account);
  }
  if (Object.hasOwn(payload, 'friends')) {
    account.friends = readList(payload.friends, MAX_FRIENDS, 'friends', (value) =>
      typeof value === 'string' && /^[A-Za-z0-9+/]{43}=$/.test(value) ? value : null);
  }
  if (Object.hasOwn(payload, 'ips')) {
    account.ips = readList(payload.ips, MAX_IPS, 'IP addresses', normalizeIp);
  }
  account.lastPulse = Date.now();
  touchObservedIp(account, request);
  json(response, 200, { peers: peerSnapshot(routeId) });
}

function handlePulse(request, response, accountId) {
  let account = accounts.get(accountId);
  const needsSync = !account;
  if (!account) {
    account = { friends: new Set(), ips: new Set(), observedIp: null, lastPulse: 0 };
    accounts.set(accountId, account);
  }
  account.lastPulse = Date.now();
  touchObservedIp(account, request);
  json(response, 200, { needsSync, peers: peerSnapshot(accountId) });
}

async function route(request, response) {
  if (request.method === 'GET' && new URL(request.url, 'https://localhost').pathname === '/healthz') {
    return json(response, 200, { ok: true });
  }
  if (request.method !== 'POST') return json(response, 405, { error: 'method not allowed' });

  try {
    const url = new URL(request.url, 'https://localhost');
    const setMatch = /^\/api\/set\/([^/]+)$/.exec(url.pathname);
    const isPulse = url.pathname === '/api/pulse';
    if (!setMatch && !isPulse) return json(response, 404, { error: 'not found' });
    let routeId;
    if (setMatch) {
      try { routeId = decodeURIComponent(setMatch[1]); }
      catch { return json(response, 400, { error: 'invalid account ID' }); }
    }
    const envelope = await requestBody(request);
    const verified = verifyEnvelope(envelope, routeId);
    if (setMatch) handleSet(request, response, verified.accountId, verified.payload);
    else handlePulse(request, response, verified.accountId);
  } catch (error) {
    if (!response.headersSent && !response.destroyed) {
      json(response, error.status || 400, { error: error.message || 'invalid request' });
    }
  }
}

const certFile = process.env.TLS_CERT_FILE || '/run/certs/fullchain.pem';
const keyFile = process.env.TLS_KEY_FILE || '/run/certs/privkey.pem';
const server = https.createServer({
  cert: fs.readFileSync(certFile),
  key: fs.readFileSync(keyFile),
  minVersion: 'TLSv1.2',
}, (request, response) => { void route(request, response); });

setInterval(() => {
  const cutoff = Date.now() - HEARTBEAT_TIMEOUT_MS;
  for (const [accountId, account] of accounts) {
    if (account.lastPulse === 0 || account.lastPulse < cutoff) accounts.delete(accountId);
  }
}, 1000).unref();

server.listen(PORT, HOST, () => {
  console.log(`Local Team discovery server listening on ${HOST}:${PORT}`);
});

for (const signal of ['SIGINT', 'SIGTERM']) {
  process.on(signal, () => server.close(() => process.exit(0)));
}
