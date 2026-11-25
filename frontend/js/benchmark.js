// "Benchmark" view: sweep graph size or density, time every (algorithm × queue) variant.
// Each sweep point is a separate POST /api/benchmarks request, so results stream in,
// progress is visible and a run can be stopped between points.

import { api } from './api.js';
import { renderLineChart } from './line-chart.js';

// Categorical palette in fixed order; a variant's colour follows its catalog position.
const SERIES_COLORS = ['#2a78d6', '#eb6834', '#1baf7a', '#eda100', '#e87ba4', '#008300', '#6250d6', '#e34948'];

const LIMITS = { maxVertices: 5_000_000, maxEdges: 30_000_000, maxPoints: 20, maxRepetitions: 50 };

const compact = new Intl.NumberFormat('en', { notation: 'compact', maximumFractionDigits: 1 });
const full = new Intl.NumberFormat('en');

function significant(v) {
  if (v === 0) return '0';
  if (Math.abs(v) >= 1000) return full.format(Math.round(v));
  return String(Number(v.toPrecision(3)));
}

const MEASURES = {
  time: {
    label: (stat) => `${stat} time (ms)`,
    unit: 'ms',
    value: (ms, row) => ms,
  },
  perEdge: {
    label: (stat) => `${stat} time per edge (ns)`,
    unit: 'ns',
    value: (ms, row) => (row.edgeCount > 0 ? (ms * 1e6) / row.edgeCount : NaN),
  },
  normalized: {
    label: (stat) => `${stat} time / (m + n log₂ n) (ns)`,
    unit: 'ns',
    value: (ms, row) => {
      const n = row.vertexCount;
      const work = row.edgeCount + (n > 1 ? n * Math.log2(n) : 1);
      return (ms * 1e6) / work;
    },
  },
};

function estimateEdges(type, n, degree, directed, connected) {
  if (type === 'complete') return n < 2 ? 0 : directed ? n * (n - 1) : (n * (n - 1)) / 2;
  if (type === 'grid') {
    const cols = Math.max(1, Math.ceil(Math.sqrt(n)));
    let count = 0;
    const rows = Math.ceil(n / cols);
    // Horizontal edges in full rows plus the last partial row, vertical edges between rows.
    for (let r = 0; r < rows; r++) {
      const inRow = Math.min(cols, n - r * cols);
      count += Math.max(0, inRow - 1);
    }
    count += Math.max(0, n - cols);
    return directed ? 2 * count : count;
  }
  let m = Math.round(directed ? n * degree : (n * degree) / 2);
  if (connected && n > 1) m = Math.max(m, n - 1);
  return m;
}

function spread(from, to, count, spacing, integer) {
  if (count <= 1 || from === to) return [from];
  const values = [];
  for (let i = 0; i < count; i++) {
    const t = i / (count - 1);
    const v = spacing === 'log' && from > 0
      ? Math.exp(Math.log(from) + t * (Math.log(to) - Math.log(from)))
      : from + t * (to - from);
    values.push(integer ? Math.round(v) : Number(v.toFixed(2)));
  }
  return [...new Set(values)];
}

/** Least-squares slope of log(y) against log(x): the empirical growth exponent. */
function logLogSlope(points) {
  const usable = points.filter((p) => p.x > 0 && p.y > 0);
  if (usable.length < 3) return null;
  const lx = usable.map((p) => Math.log(p.x));
  const ly = usable.map((p) => Math.log(p.y));
  const mx = lx.reduce((a, b) => a + b, 0) / lx.length;
  const my = ly.reduce((a, b) => a + b, 0) / ly.length;
  let num = 0;
  let den = 0;
  for (let i = 0; i < lx.length; i++) {
    num += (lx[i] - mx) * (ly[i] - my);
    den += (lx[i] - mx) ** 2;
  }
  return den > 0 ? num / den : null;
}

function download(name, type, text) {
  const url = URL.createObjectURL(new Blob([text], { type }));
  const link = document.createElement('a');
  link.href = url;
  link.download = name;
  link.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

export class Benchmark {
  constructor(root) {
    this.root = root;
    this.$ = (selector) => root.querySelector(selector);
    this.variants = [];
    this.results = null;
    this.controller = null;

    const form = this.$('#bench-form');
    form.addEventListener('input', () => this.updatePlan());
    form.addEventListener('change', () => this.updatePlan());
    form.addEventListener('submit', (e) => {
      e.preventDefault();
      this.run();
    });
    this.$('#bench-stop').addEventListener('click', () => this.controller?.abort());
    this.$('#bench-reseed').addEventListener('click', () => {
      this.$('#bench-seed').value = Math.floor(Math.random() * 100000);
      this.updatePlan();
    });

    for (const id of ['#chart-stat', '#chart-measure', '#chart-xlog', '#chart-ylog']) {
      this.$(id).addEventListener('change', () => this.renderResults());
    }
    this.$('#export-csv').addEventListener('click', () => this.exportCsv());
    this.$('#export-json').addEventListener('click', () => this.exportJson());

    new ResizeObserver(() => {
      if (!this.root.hidden) this.renderChart();
    }).observe(this.$('#chart'));

    this.updatePlan();
  }

  setCatalog(catalog, generators) {
    const queueNames = Object.fromEntries(catalog.queues.map((q) => [q.id, q.name]));
    this.variants = catalog.algorithms.flatMap((algorithm) =>
      algorithm.queues.map((queue) => {
        const queueName = queueNames[queue] ?? queue;
        const shortQueue = queueName.replace(/\s*\(.*\)\s*$/, '');
        return {
          key: `${algorithm.id}/${queue}`,
          algorithm: algorithm.id,
          queue,
          label: `${algorithm.name}, ${queueName}`,
          shortLabel: catalog.algorithms.length > 1 ? `${algorithm.name}, ${shortQueue}` : shortQueue,
        };
      }),
    );
    this.variants.forEach((variant, i) => {
      variant.color = SERIES_COLORS[i % SERIES_COLORS.length];
    });

    const box = this.$('#bench-variants');
    box.replaceChildren(
      ...this.variants.map((variant) => {
        const label = document.createElement('label');
        label.className = 'check variant';
        label.innerHTML =
          `<input type="checkbox" name="variant" value="${variant.key}" checked>` +
          `<span class="series-key" style="--series:${variant.color}"></span>` +
          `<span>${variant.label}</span>`;
        return label;
      }),
    );

    const type = this.$('#bench-type');
    type.replaceChildren(...generators.generators.map((g) => new Option(g.name, g.id)));
    this.updatePlan();
  }

  setActive(active) {
    if (active) this.renderChart();
  }

  // ------------------------------------------------------------------ plan

  readPlan() {
    const $ = this.$;
    const value = (id) => Number($(id).value);
    const sweep = this.root.querySelector('input[name="sweep"]:checked').value;
    const type = sweep === 'density' ? 'random' : $('#bench-type').value || 'random';
    const directed = $('#bench-directed').checked;
    const connected = $('#bench-connected').checked;
    const errors = [];

    let points = [];
    if (sweep === 'size') {
      const from = value('#size-from');
      const to = value('#size-to');
      const count = value('#size-points');
      const degree = value('#size-degree');
      if (!(from >= 1 && to >= from)) errors.push('Vertex counts need 1 ≤ from ≤ to.');
      if (!(count >= 1 && count <= LIMITS.maxPoints)) errors.push(`Use 1 to ${LIMITS.maxPoints} points.`);
      if (type === 'random' && !(degree >= 0)) errors.push('Average degree must be non-negative.');
      if (!errors.length) {
        points = spread(from, to, count, $('#size-spacing').value, true).map((n) => ({ x: n, n, degree }));
      }
    } else {
      const n = value('#density-n');
      const from = value('#density-from');
      const to = value('#density-to');
      const count = value('#density-points');
      if (!(n >= 1)) errors.push('The vertex count must be at least 1.');
      if (!(from >= 0 && to >= from)) errors.push('Average degrees need 0 ≤ from ≤ to.');
      if (!(count >= 1 && count <= LIMITS.maxPoints)) errors.push(`Use 1 to ${LIMITS.maxPoints} points.`);
      if (!errors.length) {
        // Geometric spacing suits the log x axis; whole degrees when the range allows it.
        const whole = from >= 1 && to - from >= count - 1;
        points = spread(from, to, count, from > 0 ? 'log' : 'linear', whole).map((degree) => ({ x: degree, n, degree }));
      }
    }

    for (const p of points) {
      p.m = estimateEdges(type, p.n, p.degree, directed, connected);
    }
    const largest = points.reduce((best, p) => (!best || p.m > best.m ? p : best), null);
    if (largest && largest.n > LIMITS.maxVertices) {
      errors.push(`The backend accepts at most ${compact.format(LIMITS.maxVertices)} vertices.`);
    }
    if (largest && largest.m > LIMITS.maxEdges) {
      errors.push(`The largest graph would have about ${compact.format(largest.m)} edges; the backend limit is ${compact.format(LIMITS.maxEdges)}.`);
    }

    const minWeight = value('#bench-min');
    const maxWeight = value('#bench-max');
    if (!(minWeight >= 0 && maxWeight >= minWeight)) errors.push('Weights need 0 ≤ min ≤ max.');
    const repetitions = value('#bench-reps');
    if (!(Number.isInteger(repetitions) && repetitions >= 1 && repetitions <= LIMITS.maxRepetitions)) {
      errors.push(`Repetitions must be 1 to ${LIMITS.maxRepetitions}.`);
    }

    const selected = [...this.root.querySelectorAll('input[name="variant"]:checked')].map((i) => i.value);
    const variants = this.variants.filter((v) => selected.includes(v.key));
    if (this.variants.length && !variants.length) errors.push('Select at least one variant.');
    if (!this.variants.length) errors.push('Waiting for the backend to list the variants.');

    return {
      sweep,
      type,
      points,
      largest,
      errors,
      repetitions,
      variants,
      graph: {
        type,
        directed,
        connected,
        minWeight,
        maxWeight,
        integerWeights: $('#bench-integer').checked,
        seed: value('#bench-seed') || 0,
      },
    };
  }

  updatePlan() {
    const sweep = this.root.querySelector('input[name="sweep"]:checked').value;
    for (const node of this.root.querySelectorAll('[data-sweep]')) node.hidden = node.dataset.sweep !== sweep;
    const type = this.$('#bench-type').value || 'random';
    this.$('#bench-type-field').hidden = sweep === 'density';
    this.$('#size-degree-field').hidden = type !== 'random';

    const plan = this.readPlan();
    const summary = this.$('#bench-plan');
    summary.classList.toggle('is-error', plan.errors.length > 0);
    if (plan.errors.length) {
      summary.textContent = plan.errors[0];
    } else {
      const xs = plan.points.map((p) => (plan.sweep === 'size' ? compact.format(p.n) : p.degree)).join(', ');
      const runs = plan.points.length * plan.variants.length * (plan.repetitions + 1);
      summary.textContent =
        `${plan.sweep === 'size' ? 'n' : 'Degree'}: ${xs}. ` +
        `Largest graph: ${compact.format(plan.largest.n)} vertices, about ${compact.format(plan.largest.m)} edges. ` +
        `${full.format(runs)} runs including warm-ups.`;
    }
    this.$('#bench-run').disabled = plan.errors.length > 0 || Boolean(this.controller);
  }

  // ------------------------------------------------------------------- run

  async run() {
    const plan = this.readPlan();
    if (plan.errors.length || this.controller) return;

    this.controller = new AbortController();
    this.results = { plan, rows: [], startedAt: new Date().toISOString() };
    this.$('#bench-run').disabled = true;
    this.$('#bench-stop').hidden = false;
    const progress = this.$('#bench-progress');
    progress.hidden = false;
    this.setError(null);
    this.renderResults();

    let completed = 0;
    let status = '';
    for (const point of plan.points) {
      const label = plan.sweep === 'size' ? `n = ${full.format(point.n)}` : `degree ${point.degree}`;
      this.setProgress(completed, plan.points.length, `Timing ${label} (${completed + 1} of ${plan.points.length})…`);
      try {
        const response = await api.benchmark(
          {
            graph: { ...plan.graph, averageDegree: point.degree },
            vertexCounts: [point.n],
            repetitions: plan.repetitions,
            variants: plan.variants.map(({ algorithm, queue }) => ({ algorithm, queue })),
          },
          this.controller.signal,
        );
        for (const m of response.measurements) {
          this.results.rows.push({ ...m, x: point.x, degree: point.degree, key: `${m.algorithm}/${m.queue}` });
        }
        completed++;
        this.renderResults();
      } catch (error) {
        if (error.name === 'AbortError') {
          status = `Stopped after ${completed} of ${plan.points.length} points.`;
        } else {
          status = `Stopped after ${completed} of ${plan.points.length} points.`;
          this.setError(`Benchmark failed at ${label}. ${error.message}`);
        }
        break;
      }
    }

    this.setProgress(completed, plan.points.length, status || `Done: ${completed} points timed.`);
    this.controller = null;
    this.$('#bench-stop').hidden = true;
    this.updatePlan();
  }

  setProgress(done, total, text) {
    const progress = this.$('#bench-progress');
    progress.querySelector('.bar span').style.width = `${total ? (done / total) * 100 : 0}%`;
    progress.querySelector('p').textContent = text;
  }

  setError(text) {
    const node = this.$('#bench-error');
    node.hidden = !text;
    node.textContent = text ?? '';
  }

  // ---------------------------------------------------------------- results

  seriesData() {
    if (!this.results) return [];
    const stat = this.$('#chart-stat').value;
    const measure = MEASURES[this.$('#chart-measure').value];
    const field = `${stat}Ms`;
    return this.results.plan.variants.map((variant) => {
      const rows = this.results.rows.filter((r) => r.key === variant.key);
      return {
        ...variant,
        rows,
        points: rows.map((row) => ({
          x: row.x,
          y: measure.value(row[field], row),
          lo: measure.value(row.minMs, row),
          hi: measure.value(row.maxMs, row),
        })),
      };
    });
  }

  renderResults() {
    const hasRows = Boolean(this.results?.rows.length);
    this.$('#chart-empty').hidden = hasRows;
    this.$('#chart').hidden = !hasRows;
    this.$('#export-csv').disabled = !hasRows;
    this.$('#export-json').disabled = !hasRows;
    this.renderChart();
    this.renderLegend();
    this.renderFindings();
    this.renderTable();
  }

  renderChart() {
    const chart = this.$('#chart');
    if (!this.results?.rows.length) {
      chart.replaceChildren();
      return;
    }
    const stat = this.$('#chart-stat').value;
    const statName = { median: 'Median', mean: 'Mean', min: 'Minimum' }[stat];
    const measureKey = this.$('#chart-measure').value;
    const measure = MEASURES[measureKey];
    const sweep = this.results.plan.sweep;
    const unit = measure.unit;

    renderLineChart(chart, {
      series: this.seriesData(),
      xLabel: sweep === 'size' ? 'Vertices (n)' : 'Average degree (m / n)',
      yLabel: measure.label(statName),
      xLog: this.$('#chart-xlog').checked,
      yLog: this.$('#chart-ylog').checked,
      formatX: (v) => (sweep === 'size' ? compact.format(v) : significant(v)),
      formatY: significant,
      formatValue: (v) => `${significant(v)} ${unit}`,
      formatTooltipX: (v) => {
        const row = this.results.rows.find((r) => r.x === v);
        const edges = row ? `, m = ${full.format(row.edgeCount)}` : '';
        return sweep === 'size' ? `n = ${full.format(v)}${edges}` : `Degree ${v} (n = ${full.format(row?.vertexCount ?? 0)}${edges})`;
      },
    });
  }

  renderLegend() {
    const legend = this.$('#chart-legend');
    if (!this.results?.rows.length) {
      legend.replaceChildren();
      return;
    }
    const xName = this.results.plan.sweep === 'size' ? 'n' : 'degree';
    legend.replaceChildren(
      ...this.seriesData().map((series) => {
        const slope = logLogSlope(series.rows.map((r) => ({ x: r.x, y: r.medianMs })));
        const item = document.createElement('li');
        item.innerHTML =
          `<span class="series-key" style="--series:${series.color}"></span>` +
          `<span class="legend-label">${series.label}</span>` +
          (slope === null
            ? ''
            : `<span class="legend-slope" title="Least-squares slope of log(median time) against log(${xName})">time ∝ ${xName}<sup>${slope.toFixed(2)}</sup></span>`);
        return item;
      }),
    );
  }

  renderFindings() {
    const box = this.$('#bench-findings');
    if (!this.results?.rows.length) {
      box.replaceChildren();
      box.hidden = true;
      return;
    }
    box.hidden = false;
    const series = this.seriesData();
    const items = [];

    // Compare variants at the largest x every variant has reached.
    const shared = [...new Set(this.results.rows.map((r) => r.x))]
      .filter((x) => series.every((s) => s.rows.some((r) => r.x === x)))
      .sort((a, b) => a - b);
    const at = shared[shared.length - 1];
    if (at !== undefined && series.length > 1) {
      const rows = series.map((s) => ({ s, row: s.rows.find((r) => r.x === at) }));
      rows.sort((a, b) => a.row.medianMs - b.row.medianMs);
      const fastest = rows[0];
      const where = this.results.plan.sweep === 'size'
        ? `n = ${full.format(at)}`
        : `average degree ${at}`;
      const others = rows.slice(1).map(({ s, row }) =>
        `${s.shortLabel} ${significant(row.medianMs)} ms (${(row.medianMs / fastest.row.medianMs).toFixed(2)}× slower)`);
      items.push(
        `At ${where} (m = ${full.format(fastest.row.edgeCount)}), ${fastest.s.shortLabel} is fastest with a median of ` +
        `${significant(fastest.row.medianMs)} ms. ${others.join('; ')}.`,
      );

      // How noisy are those medians? Overlapping min–max ranges make the ranking unreliable.
      const [a, b] = rows;
      if (b && a.row.maxMs >= b.row.minMs) {
        items.push(`The min–max ranges of the two fastest variants overlap at this size, so their order may change between runs. Add repetitions before drawing conclusions.`);
      }
    }

    const mismatches = this.results.rows.filter((r) => !r.matchesReference);
    if (mismatches.length) {
      const list = mismatches.map((r) => `${r.queue} at x = ${r.x}`).join(', ');
      items.push(`Distances differ from the reference variant: ${list}. Treat those timings as invalid.`);
    } else {
      items.push('Every variant produced the same distances as the reference variant.');
    }

    box.innerHTML = `<h2>What the numbers say</h2><ul>${items.map((t) => `<li>${t}</li>`).join('')}</ul>`;
  }

  renderTable() {
    const table = this.$('#bench-table');
    if (!this.results?.rows.length) {
      table.replaceChildren();
      return;
    }
    const byKey = Object.fromEntries(this.results.plan.variants.map((v) => [v.key, v]));
    const rows = [...this.results.rows].sort((a, b) => a.x - b.x || a.key.localeCompare(b.key));
    const ms = (v) => significant(v);
    table.innerHTML =
      `<thead><tr><th scope="col">Variant</th>${this.results.plan.sweep === 'density' ? '<th scope="col" class="num">Degree</th>' : ''}` +
      '<th scope="col" class="num">n</th><th scope="col" class="num">m</th>' +
      '<th scope="col" class="num">Median (ms)</th><th scope="col" class="num">Mean (ms)</th>' +
      '<th scope="col" class="num">Min (ms)</th><th scope="col" class="num">Max (ms)</th>' +
      '<th scope="col" class="num">Std. dev. (ms)</th><th scope="col">Distances</th></tr></thead><tbody>' +
      rows
        .map((r) => {
          const v = byKey[r.key];
          return (
            `<tr><th scope="row"><span class="series-key" style="--series:${v?.color}"></span>${v?.shortLabel ?? r.key}</th>` +
            (this.results.plan.sweep === 'density' ? `<td class="num">${r.degree}</td>` : '') +
            `<td class="num">${full.format(r.vertexCount)}</td><td class="num">${full.format(r.edgeCount)}</td>` +
            `<td class="num">${ms(r.medianMs)}</td><td class="num">${ms(r.meanMs)}</td>` +
            `<td class="num">${ms(r.minMs)}</td><td class="num">${ms(r.maxMs)}</td><td class="num">${ms(r.stddevMs)}</td>` +
            `<td class="${r.matchesReference ? 'ok' : 'bad'}">${r.matchesReference ? 'Match' : 'Mismatch'}</td></tr>`
          );
        })
        .join('') +
      '</tbody>';
  }

  exportCsv() {
    if (!this.results) return;
    const header = ['algorithm', 'queue', 'averageDegree', 'vertexCount', 'edgeCount', 'medianMs', 'meanMs', 'minMs', 'maxMs', 'stddevMs', 'matchesReference', 'timesMs'];
    const lines = this.results.rows.map((r) =>
      [r.algorithm, r.queue, r.degree, r.vertexCount, r.edgeCount, r.medianMs, r.meanMs, r.minMs, r.maxMs, r.stddevMs, r.matchesReference, `"${r.timesMs.join(';')}"`].join(','));
    download('benchmark.csv', 'text/csv', [header.join(','), ...lines].join('\n'));
  }

  exportJson() {
    if (!this.results) return;
    const { plan, rows, startedAt } = this.results;
    const settings = {
      sweep: plan.sweep,
      graph: plan.graph,
      repetitions: plan.repetitions,
      points: plan.points.map(({ n, degree }) => ({ vertexCount: n, averageDegree: degree })),
      variants: plan.variants.map(({ algorithm, queue }) => ({ algorithm, queue })),
    };
    download('benchmark.json', 'application/json', JSON.stringify({ startedAt, settings, measurements: rows }, null, 2));
  }
}
