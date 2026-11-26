// Minimal SVG line chart: one line per series, min–max whiskers, crosshair tooltip.

const NS = 'http://www.w3.org/2000/svg';
const HOVER_RADIUS_PX = 8; // how close to a line the pointer must be to highlight it

function svgEl(tag, attrs = {}, parent = null) {
  const node = document.createElementNS(NS, tag);
  for (const [key, value] of Object.entries(attrs)) node.setAttribute(key, value);
  if (parent) parent.appendChild(node);
  return node;
}

function niceStep(span, count) {
  const raw = span / Math.max(1, count);
  const power = 10 ** Math.floor(Math.log10(raw));
  const unit = raw / power;
  const nice = unit < 1.5 ? 1 : unit < 3 ? 2 : unit < 7 ? 5 : 10;
  return nice * power;
}

function linearScale(min, max, from, to, { zero = false } = {}) {
  let lo = zero ? Math.min(0, min) : min;
  let hi = max;
  if (hi === lo) {
    hi = lo === 0 ? 1 : lo * 1.1;
    if (!zero) lo = lo * 0.9;
  }
  const step = niceStep(hi - lo, 5);
  if (zero) hi = Math.ceil(hi / step) * step;
  const ticks = [];
  for (let t = Math.ceil(lo / step) * step; t <= hi + step * 1e-9; t += step) {
    ticks.push(Number(t.toPrecision(12)));
  }
  const map = (v) => from + ((v - lo) / (hi - lo)) * (to - from);
  return { map, ticks, lo, hi };
}

function logScale(min, max, from, to) {
  const lmin = Math.log10(min);
  const lmax = Math.log10(max);
  const pad = Math.max(0.04, (lmax - lmin) * 0.04);
  const lo = lmax === lmin ? lmin - 0.5 : lmin - pad;
  const hi = lmax === lmin ? lmax + 0.5 : lmax + pad;
  const ticks = [];
  const decades = hi - lo;
  const multipliers = decades < 1.2 ? [1, 2, 3, 5] : decades < 3 ? [1, 2, 5] : [1];
  for (let p = Math.floor(lo); p <= Math.ceil(hi); p++) {
    for (const m of multipliers) {
      const value = m * 10 ** p;
      const l = Math.log10(value);
      if (l >= lo && l <= hi) ticks.push(value);
    }
  }
  const map = (v) => from + ((Math.log10(v) - lo) / (hi - lo)) * (to - from);
  return { map, ticks, lo: 10 ** lo, hi: 10 ** hi };
}

/**
 * config: {
 *   series: [{ key, label, color, points: [{ x, y, lo?, hi? }] }],
 *   xLabel, yLabel, xLog, yLog, formatX(v), formatY(v), formatTooltipX(v)
 * }
 */
export function renderLineChart(container, config) {
  container.replaceChildren();
  const width = Math.max(320, container.clientWidth);
  const height = Math.max(260, Math.min(440, Math.round(width * 0.5)));
  const margin = { top: 16, right: config.series.length <= 4 ? 120 : 24, bottom: 52, left: 72 };

  const all = config.series.flatMap((s) => s.points);
  const usable = (v) => Number.isFinite(v) && (!config.yLog || v > 0);
  const xs = all.map((p) => p.x).filter((v) => Number.isFinite(v) && (!config.xLog || v > 0));
  const ys = all.flatMap((p) => [p.y, p.lo, p.hi]).filter(usable);
  if (xs.length === 0 || ys.length === 0) return;

  const x = config.xLog
    ? logScale(Math.min(...xs), Math.max(...xs), margin.left, width - margin.right)
    : linearScale(Math.min(...xs), Math.max(...xs), margin.left, width - margin.right);
  const y = config.yLog
    ? logScale(Math.min(...ys), Math.max(...ys), height - margin.bottom, margin.top)
    : linearScale(Math.min(...ys), Math.max(...ys), height - margin.bottom, margin.top, { zero: true });

  const svg = svgEl('svg', {
    width,
    height,
    viewBox: `0 0 ${width} ${height}`,
    class: 'line-chart',
    role: 'img',
    'aria-label': `${config.yLabel} by ${config.xLabel}`,
  }, container);

  const grid = svgEl('g', { class: 'grid' }, svg);
  for (const t of y.ticks) {
    const py = y.map(t);
    svgEl('line', { x1: margin.left, x2: width - margin.right, y1: py, y2: py }, grid);
    const label = svgEl('text', { x: margin.left - 10, y: py, class: 'tick tick-y' }, svg);
    label.textContent = config.formatY(t);
  }
  const xTicks = x.ticks.length > 12 ? x.ticks.filter((_, i) => i % 2 === 0) : x.ticks;
  for (const t of xTicks) {
    const px = x.map(t);
    svgEl('line', { x1: px, x2: px, y1: height - margin.bottom, y2: height - margin.bottom + 5, class: 'tick-mark' }, svg);
    const label = svgEl('text', { x: px, y: height - margin.bottom + 18, class: 'tick tick-x' }, svg);
    label.textContent = config.formatX(t);
  }
  svgEl('line', {
    x1: margin.left, x2: width - margin.right,
    y1: height - margin.bottom, y2: height - margin.bottom, class: 'axis',
  }, svg);

  const xTitle = svgEl('text', { x: (margin.left + width - margin.right) / 2, y: height - 8, class: 'axis-title' }, svg);
  xTitle.textContent = config.xLabel;
  const yTitle = svgEl('text', {
    x: -(margin.top + height - margin.bottom) / 2, y: 16, class: 'axis-title', transform: 'rotate(-90)',
  }, svg);
  yTitle.textContent = config.yLabel;

  const plot = svgEl('g', { class: 'plot' }, svg);
  const groups = new Map(); // series key -> { g, points (screen coords) }
  for (const series of config.series) {
    const points = series.points
      .filter((p) => usable(p.y) && Number.isFinite(p.x) && (!config.xLog || p.x > 0))
      .sort((a, b) => a.x - b.x);
    const g = svgEl('g', { class: 'series', style: `--series:${series.color}` }, plot);
    groups.set(series.key, { g, label: null, xy: points.map((p) => [x.map(p.x), y.map(p.y)]) });
    for (const p of points) {
      if (usable(p.lo) && usable(p.hi) && p.hi > p.lo) {
        const px = x.map(p.x);
        svgEl('line', { x1: px, x2: px, y1: y.map(p.lo), y2: y.map(p.hi), class: 'whisker' }, g);
        svgEl('line', { x1: px - 4, x2: px + 4, y1: y.map(p.lo), y2: y.map(p.lo), class: 'whisker' }, g);
        svgEl('line', { x1: px - 4, x2: px + 4, y1: y.map(p.hi), y2: y.map(p.hi), class: 'whisker' }, g);
      }
    }
    if (points.length > 1) {
      const d = points.map((p, i) => `${i ? 'L' : 'M'}${x.map(p.x)},${y.map(p.y)}`).join(' ');
      svgEl('path', { d, class: 'line' }, g);
    }
    for (const p of points) {
      svgEl('circle', { cx: x.map(p.x), cy: y.map(p.y), r: 4, class: 'dot' }, g);
    }
  }

  // Direct labels at the end of each line (only for a few series), nudged apart vertically.
  if (config.series.length <= 4) {
    const ends = config.series
      .map((s) => {
        const points = s.points.filter((p) => usable(p.y)).sort((a, b) => a.x - b.x);
        const last = points[points.length - 1];
        return last ? { s, px: x.map(last.x), py: y.map(last.y) } : null;
      })
      .filter(Boolean)
      .sort((a, b) => a.py - b.py);
    for (let i = 1; i < ends.length; i++) {
      ends[i].py = Math.max(ends[i].py, ends[i - 1].py + 15);
    }
    for (const end of ends) {
      const label = svgEl('text', { x: end.px + 9, y: end.py, class: 'direct-label' }, svg);
      label.textContent = end.s.shortLabel ?? end.s.label;
      groups.get(end.s.key).label = label;
    }
  }

  // Hover: snap to the nearest measured x and list every series there.
  const crosshair = svgEl('line', {
    y1: margin.top, y2: height - margin.bottom, class: 'crosshair', visibility: 'hidden',
  }, svg);
  const hitbox = svgEl('rect', {
    x: margin.left, y: margin.top,
    width: width - margin.left - margin.right, height: height - margin.top - margin.bottom,
    fill: 'transparent',
  }, svg);

  const tooltip = document.createElement('div');
  tooltip.className = 'chart-tooltip';
  tooltip.hidden = true;
  container.appendChild(tooltip);

  // The hovered line is the one closest to the pointer vertically at the pointer's x.
  const lineAt = (xy, mx) => {
    if (xy.length === 0) return Infinity;
    if (mx <= xy[0][0]) return xy[0][1];
    for (let i = 1; i < xy.length; i++) {
      const [x0, y0] = xy[i - 1];
      const [x1, y1] = xy[i];
      if (mx <= x1) return x1 === x0 ? y1 : y0 + ((mx - x0) / (x1 - x0)) * (y1 - y0);
    }
    return xy[xy.length - 1][1];
  };
  const setHot = (key) => {
    svg.classList.toggle('has-hot', key != null);
    for (const [k, { g, label }] of groups) {
      g.classList.toggle('is-hot', k === key);
      label?.classList.toggle('is-hot', k === key);
      if (k === key) plot.appendChild(g); // draw on top
    }
  };

  const uniqueX = [...new Set(xs)].sort((a, b) => a - b);
  hitbox.addEventListener('pointermove', (event) => {
    const box = svg.getBoundingClientRect();
    const mx = event.clientX - box.left;
    const my = event.clientY - box.top;
    let hot = null;
    let hotDist = Infinity;
    for (const [k, { xy }] of groups) {
      const dist = Math.abs(lineAt(xy, mx) - my);
      if (dist < hotDist) { hot = k; hotDist = dist; }
    }
    // Highlight only when the pointer is on (near) a line; elsewhere show the plain crosshair.
    if (hotDist > HOVER_RADIUS_PX || groups.size < 2) hot = null;
    setHot(hot);
    let best = uniqueX[0];
    for (const v of uniqueX) if (Math.abs(x.map(v) - mx) < Math.abs(x.map(best) - mx)) best = v;
    const px = x.map(best);
    crosshair.setAttribute('x1', px);
    crosshair.setAttribute('x2', px);
    crosshair.setAttribute('visibility', 'visible');

    const rows = config.series
      .map((s) => ({ s, p: s.points.find((p) => p.x === best) }))
      .filter(({ p }) => p && Number.isFinite(p.y));
    tooltip.innerHTML =
      `<div class="tt-title">${config.formatTooltipX(best)}</div>` +
      rows
        .map(({ s, p }) =>
          `<div class="tt-row${s.key === hot ? ' is-hot' : ''}"><span class="tt-key" style="--series:${s.color}"></span>` +
          `<span class="tt-label">${s.label}</span><span class="tt-value">${(config.formatValue ?? config.formatY)(p.y)}</span></div>`)
        .join('');
    tooltip.hidden = false;
    const tw = tooltip.offsetWidth;
    const left = px + 14 + tw > width ? px - 14 - tw : px + 14;
    tooltip.style.left = `${left}px`;
    tooltip.style.top = `${margin.top + 4}px`;
  });
  hitbox.addEventListener('pointerleave', () => {
    crosshair.setAttribute('visibility', 'hidden');
    tooltip.hidden = true;
    setHot(null);
  });
}
