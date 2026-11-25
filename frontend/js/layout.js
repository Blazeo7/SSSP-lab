// Vertex placement. The backend returns graphs without coordinates, so the UI lays them out.
// All coordinates live in a fixed world box that the SVG viewBox maps onto the screen.

export const WORLD = { width: 1000, height: 640, margin: 56 };

function mulberry32(seed) {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

/** Scales and centres points into the world box (minus margins). */
export function fitToWorld(points, stretch = false) {
  if (points.length === 0) return points;
  const xs = points.map((p) => p.x);
  const ys = points.map((p) => p.y);
  const minX = Math.min(...xs);
  const maxX = Math.max(...xs);
  const minY = Math.min(...ys);
  const maxY = Math.max(...ys);
  const innerW = WORLD.width - 2 * WORLD.margin;
  const innerH = WORLD.height - 2 * WORLD.margin;
  const spanX = maxX - minX;
  const spanY = maxY - minY;
  const fitX = spanX > 0 ? innerW / spanX : Infinity;
  const fitY = spanY > 0 ? innerH / spanY : Infinity;
  const uniform = Math.min(fitX, fitY);
  const base = Number.isFinite(uniform) ? uniform : 1;
  // Stretch along the roomier axis to use the wide canvas, but at most by MAX_STRETCH.
  const MAX_STRETCH = stretch ? 1.6 : 1;
  const sx = Number.isFinite(fitX) ? Math.min(fitX, base * MAX_STRETCH) : base;
  const sy = Number.isFinite(fitY) ? Math.min(fitY, base * MAX_STRETCH) : base;
  const offX = WORLD.margin + (innerW - spanX * sx) / 2;
  const offY = WORLD.margin + (innerH - spanY * sy) / 2;
  return points.map((p) => ({ x: offX + (p.x - minX) * sx, y: offY + (p.y - minY) * sy }));
}

/** Matches the backend grid generator: vertex v sits at row v / cols, column v % cols. */
export function gridLayout(n) {
  const cols = Math.max(1, Math.ceil(Math.sqrt(n)));
  const points = [];
  for (let v = 0; v < n; v++) points.push({ x: v % cols, y: Math.floor(v / cols) });
  return fitToWorld(points);
}

export function circleLayout(n) {
  if (n === 1) return [{ x: WORLD.width / 2, y: WORLD.height / 2 }];
  const points = [];
  for (let v = 0; v < n; v++) {
    const angle = -Math.PI / 2 + (2 * Math.PI * v) / n;
    points.push({ x: Math.cos(angle), y: Math.sin(angle) });
  }
  return fitToWorld(points);
}

/** Fruchterman–Reingold force-directed layout; deterministic for a given seed. */
export function forceLayout(n, edges, seed = 1) {
  if (n <= 2) return circleLayout(n);

  const random = mulberry32(seed);
  const W = WORLD.width;
  const H = WORLD.height;
  const k = Math.sqrt((W * H) / n) * 0.7;
  const pos = circleLayout(n).map((p) => ({
    x: p.x + (random() - 0.5) * 40,
    y: p.y + (random() - 0.5) * 40,
  }));

  const pairs = new Set();
  const links = [];
  for (const { from, to } of edges) {
    if (from === to) continue;
    const key = from < to ? `${from}-${to}` : `${to}-${from}`;
    if (pairs.has(key)) continue;
    pairs.add(key);
    links.push([from, to]);
  }

  const iterations = 320;
  const dx = new Float64Array(n);
  const dy = new Float64Array(n);
  let temperature = W / 8;

  for (let it = 0; it < iterations; it++) {
    dx.fill(0);
    dy.fill(0);

    for (let i = 0; i < n; i++) {
      for (let j = i + 1; j < n; j++) {
        let ddx = pos[i].x - pos[j].x;
        let ddy = pos[i].y - pos[j].y;
        let dist = Math.hypot(ddx, ddy);
        if (dist < 0.01) {
          ddx = random() - 0.5;
          ddy = random() - 0.5;
          dist = 0.01;
        }
        const force = (k * k) / dist;
        const fx = (ddx / dist) * force;
        const fy = (ddy / dist) * force;
        dx[i] += fx;
        dy[i] += fy;
        dx[j] -= fx;
        dy[j] -= fy;
      }
    }

    for (const [a, b] of links) {
      const ddx = pos[a].x - pos[b].x;
      const ddy = pos[a].y - pos[b].y;
      const dist = Math.max(Math.hypot(ddx, ddy), 0.01);
      const force = (dist * dist) / k;
      const fx = (ddx / dist) * force;
      const fy = (ddy / dist) * force;
      dx[a] -= fx;
      dy[a] -= fy;
      dx[b] += fx;
      dy[b] += fy;
    }

    // Weak gravity keeps disconnected pieces from drifting apart.
    for (let i = 0; i < n; i++) {
      dx[i] += (W / 2 - pos[i].x) * 0.02 * k / 50;
      dy[i] += (H / 2 - pos[i].y) * 0.02 * k / 50;
    }

    for (let i = 0; i < n; i++) {
      const len = Math.hypot(dx[i], dy[i]);
      if (len > 0) {
        const step = Math.min(len, temperature);
        pos[i].x += (dx[i] / len) * step;
        pos[i].y += (dy[i] / len) * step;
      }
    }
    temperature = Math.max(1, temperature * 0.975);
  }

  return fitToWorld(pos, true);
}

/** Picks a layout that suits the generator family. */
export function layoutFor(type, n, edges, seed) {
  if (type === 'grid') return gridLayout(n);
  if (type === 'complete') return circleLayout(n);
  return forceLayout(n, edges, seed);
}
