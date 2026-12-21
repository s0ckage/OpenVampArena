import { lstat, realpath } from 'node:fs/promises';
import { join, resolve } from 'node:path';

const serverId = '([a-z0-9][a-z0-9-]{0,47})';
const descriptorRoute = new RegExp(`^/v1/matches/${serverId}/([1-9][0-9]{0,9})/replay$`);
const mediaRoute = new RegExp(`^/replays/${serverId}/([0-9a-f]{64})\\.ovareplay$`);
const maxReplayBytes = 1024 ** 3;

function sendStatus(response, status) {
  response.writeHead(status, { 'Cache-Control': 'no-store' });
  response.end();
  return true;
}

// Mount this behind the existing HTTPS website and reuse its shared transfer
// budget. Only the replay descriptor and verified publication are routed.
export function createPublicReplayRoutes({ apiRoot, mediaRoot, streamLargeFile, readerToken = '' }) {
  const api = new URL(apiRoot);
  if (api.protocol !== 'http:' || api.hostname !== '127.0.0.1' || api.pathname !== '/' ||
      api.username || api.password || api.search || api.hash) {
    throw new Error('The OVAStats API must be a loopback origin');
  }
  const root = resolve(mediaRoot);
  const headers = readerToken ? { Authorization: `Bearer ${readerToken}` } : {};

  return async function handlePublicReplay(request, response, url) {
    const descriptor = descriptorRoute.exec(url.pathname);
    const media = mediaRoute.exec(url.pathname);
    if (!descriptor && !media) return false;
    if (request.method !== 'GET' && request.method !== 'HEAD') {
      response.setHeader('Allow', 'GET, HEAD');
      return sendStatus(response, 405);
    }
    if (url.search) return sendStatus(response, 400);

    if (descriptor) {
      const matchId = Number(descriptor[2]);
      if (matchId > 2147483646) return sendStatus(response, 404);
      try {
        const upstream = await fetch(new URL(descriptor[0], api), {
          headers, redirect: 'error', signal: AbortSignal.timeout(2500),
        });
        if (upstream.status === 404) return sendStatus(response, 404);
        if (!upstream.ok) return sendStatus(response, 503);
        const data = await upstream.json();
        const replay = data.replay;
        if (data.schema !== 1 || data.server !== descriptor[1] || data.id !== matchId ||
            replay?.format !== 'OVAREP02' || !/^[0-9a-f]{64}$/.test(replay.sha256) ||
            !Number.isSafeInteger(replay.bytes) || replay.bytes <= 0 || replay.bytes > maxReplayBytes) {
          return sendStatus(response, 502);
        }
        const body = JSON.stringify({
          schema: 1, server: data.server, id: matchId,
          replay: { format: replay.format, sha256: replay.sha256, bytes: replay.bytes },
        });
        response.writeHead(200, {
          'Cache-Control': 'public, max-age=60',
          'Content-Type': 'application/json',
          'Content-Length': Buffer.byteLength(body),
        });
        response.end(request.method === 'GET' ? body : undefined);
        return true;
      } catch {
        return sendStatus(response, 503);
      }
    }

    const file = join(root, media[1], `${media[2]}.ovareplay`);
    try {
      if (await realpath(file) !== file) return sendStatus(response, 404);
      const stat = await lstat(file);
      if (!stat.isFile() || stat.size <= 0 || stat.size > maxReplayBytes) {
        return sendStatus(response, 404);
      }
      streamLargeFile(file, stat, request, response, 'application/octet-stream', true);
      return true;
    } catch (error) {
      return sendStatus(response, error.code === 'ENOENT' ? 404 : 503);
    }
  };
}
