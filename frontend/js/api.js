// Thin client for the C++ REST backend (see backend/architecture.md).

const STORAGE_KEY = 'sp.apiBase';

// The server's config.js picks the default; see tools/serve_frontend.py.
function defaultBase() {
  const { apiBase, apiPort } = window.spConfig ?? {};
  if (apiBase) return apiBase;
  if (apiPort) return `http://${location.hostname}:${apiPort}/api`;
  return 'http://127.0.0.1:8080/api';
}

export function apiBase() {
  const fromQuery = new URLSearchParams(location.search).get('api');
  return (fromQuery || localStorage.getItem(STORAGE_KEY) || defaultBase()).replace(/\/+$/, '');
}

export function setApiBase(url) {
  if (url && url.trim()) {
    localStorage.setItem(STORAGE_KEY, url.trim());
  } else {
    localStorage.removeItem(STORAGE_KEY);
  }
}

export class ApiError extends Error {
  constructor(message, { status = 0, code = 'error', field = null } = {}) {
    super(message);
    this.status = status;
    this.code = code;
    this.field = field;
  }
}

async function request(method, path, body, signal) {
  const base = apiBase();
  let response;
  try {
    response = await fetch(base + path, {
      method,
      headers: body === undefined ? undefined : { 'Content-Type': 'application/json' },
      body: body === undefined ? undefined : JSON.stringify(body),
      signal,
    });
  } catch (error) {
    if (error.name === 'AbortError') throw error;
    throw new ApiError(`Can't reach the backend at ${base}.`, { code: 'unreachable' });
  }

  const text = await response.text();
  let data = null;
  try {
    data = text ? JSON.parse(text) : null;
  } catch {
    // Non-JSON body; handled below.
  }

  if (!response.ok) {
    const error = data?.error ?? {};
    const message = error.field ? `${error.field}: ${error.message}` : error.message;
    throw new ApiError(message ?? `Request failed with HTTP ${response.status}.`, {
      status: response.status,
      code: error.code,
      field: error.field,
    });
  }
  return data;
}

export const api = {
  health: (signal) => request('GET', '/health', undefined, signal),
  catalog: () => request('GET', '/algorithms'),
  generators: () => request('GET', '/graphs/generators'),
  generate: (config) => request('POST', '/graphs/generate', config),
  simulate: (body) => request('POST', '/simulations', body),
  benchmark: (body, signal) => request('POST', '/benchmarks', body, signal),
};
