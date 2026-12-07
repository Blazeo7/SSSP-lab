// Turns a chart drawn by line-chart.js into a standalone SVG or PNG file. The live chart is styled
// by style.css and CSS variables; an exported file has no stylesheet, so every element gets its
// computed style inline, in the current theme.

const NS = 'http://www.w3.org/2000/svg';

// Presentation properties the chart's CSS sets; text elements also get the font ones.
const SHAPE_PROPERTIES = [
  'fill', 'fill-opacity', 'stroke', 'stroke-width', 'stroke-opacity', 'stroke-dasharray',
  'stroke-linecap', 'stroke-linejoin', 'opacity',
];
const TEXT_PROPERTIES = [...SHAPE_PROPERTIES, 'font-family', 'font-size', 'font-weight', 'text-anchor', 'dominant-baseline'];
// SVG initial values; a computed value equal to one of these is left out of the file.
const DEFAULTS = {
  fill: 'rgb(0, 0, 0)', 'fill-opacity': '1', stroke: 'none', 'stroke-width': '1px', 'stroke-opacity': '1',
  'stroke-dasharray': 'none', 'stroke-linecap': 'butt', 'stroke-linejoin': 'miter', opacity: '1',
  'font-weight': '400', 'text-anchor': 'start', 'dominant-baseline': 'auto',
};

const LEGEND = { rowHeight: 18, columnWidth: 230, keyWidth: 16, top: 10, bottom: 12 };

/** Resolves `var(--name)` against the document root, so the file keeps the theme's colour. */
function resolveColor(value) {
  const match = /^var\((--[\w-]+)\)$/.exec(String(value).trim());
  return match ? getComputedStyle(document.documentElement).getPropertyValue(match[1]).trim() : value;
}

function svgEl(tag, attrs, parent) {
  const node = document.createElementNS(NS, tag);
  for (const [key, value] of Object.entries(attrs)) node.setAttribute(key, value);
  parent.appendChild(node);
  return node;
}

/**
 * Builds the file version of a rendered chart.
 * svg: the live <svg class="line-chart">; series: [{ label, color }] for the legend, which is added
 * below the plot when the chart has no direct labels (more than four series).
 * Returns { markup, width, height }.
 */
export function exportChartSvg(svg, series) {
  const width = Number(svg.getAttribute('width'));
  const plotHeight = Number(svg.getAttribute('height'));
  const clone = svg.cloneNode(true);

  // Walk both trees in the same order: copy computed styles, drop interaction-only elements.
  const source = [svg, ...svg.querySelectorAll('*')];
  const target = [clone, ...clone.querySelectorAll('*')];
  const interactive = [];
  source.forEach((node, i) => {
    const copy = target[i];
    if (node.classList.contains('crosshair') || (node.tagName === 'rect' && node.getAttribute('fill') === 'transparent')) {
      interactive.push(copy);
      return;
    }
    const computed = getComputedStyle(node);
    const style = (node.tagName === 'text' ? TEXT_PROPERTIES : SHAPE_PROPERTIES)
      .map((property) => [property, computed.getPropertyValue(property)])
      .filter(([property, value]) => value && value !== DEFAULTS[property])
      .map(([property, value]) => `${property}:${value}`)
      .join(';');
    copy.removeAttribute('class');
    copy.removeAttribute('style');
    if (node !== svg && style) copy.setAttribute('style', style);
  });
  for (const node of interactive) node.remove();

  const hasDirectLabels = svg.querySelector('.direct-label') !== null;
  const columns = Math.max(1, Math.floor((width - 72) / LEGEND.columnWidth));
  const legendRows = hasDirectLabels ? 0 : Math.ceil(series.length / columns);
  const height = plotHeight + (legendRows ? LEGEND.top + legendRows * LEGEND.rowHeight + LEGEND.bottom : 0);

  clone.setAttribute('xmlns', NS);
  clone.setAttribute('width', width);
  clone.setAttribute('height', height);
  clone.setAttribute('viewBox', `0 0 ${width} ${height}`);
  clone.removeAttribute('role');

  const background = document.createElementNS(NS, 'rect');
  for (const [key, value] of Object.entries({ x: 0, y: 0, width, height, fill: resolveColor('var(--surface)') })) {
    background.setAttribute(key, value);
  }
  clone.insertBefore(background, clone.firstChild);

  if (legendRows) {
    const label = svg.querySelector('.axis-title');
    const font = label ? getComputedStyle(label).getPropertyValue('font-family') : 'monospace';
    const legend = svgEl('g', {}, clone);
    series.forEach((s, i) => {
      const x = 72 + (i % columns) * LEGEND.columnWidth;
      const y = plotHeight + LEGEND.top + Math.floor(i / columns) * LEGEND.rowHeight + LEGEND.rowHeight / 2;
      svgEl('line', { x1: x, x2: x + LEGEND.keyWidth, y1: y, y2: y, stroke: resolveColor(s.color), 'stroke-width': 3, 'stroke-linecap': 'round' }, legend);
      const text = svgEl('text', {
        x: x + LEGEND.keyWidth + 8, y,
        style: `font-family:${font};font-size:11.5px;font-weight:600;dominant-baseline:central;fill:${resolveColor('var(--text-2)')}`,
      }, legend);
      text.textContent = s.label;
    });
  }

  const markup = `<?xml version="1.0" encoding="UTF-8"?>\n${new XMLSerializer().serializeToString(clone)}\n`;
  return { markup, width, height };
}

/** Rasterizes exported SVG markup at `scale` × its size. Resolves to a PNG Blob. */
export async function svgToPng({ markup, width, height }, scale = 2) {
  const url = URL.createObjectURL(new Blob([markup], { type: 'image/svg+xml' }));
  try {
    const image = new Image();
    await new Promise((resolve, reject) => {
      image.onload = resolve;
      image.onerror = () => reject(new Error('The chart could not be rendered as an image.'));
      image.src = url;
    });
    const canvas = document.createElement('canvas');
    canvas.width = Math.round(width * scale);
    canvas.height = Math.round(height * scale);
    const context = canvas.getContext('2d');
    context.scale(scale, scale);
    context.drawImage(image, 0, 0, width, height);
    return await new Promise((resolve, reject) => {
      canvas.toBlob((blob) => (blob ? resolve(blob) : reject(new Error('The PNG could not be created.'))), 'image/png');
    });
  } finally {
    URL.revokeObjectURL(url);
  }
}
