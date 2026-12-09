// "Benchmark" view: sweep graph size or density, time every (algorithm × queue) variant.
// Each sweep point is a separate POST /api/benchmarks request, so results stream in,
// progress is visible and a run can be stopped between points.

import { api } from './api.js';
import { PARAMETERS_FORMAT, PARAMETERS_VERSION, fileStem, parseParameters } from './bench-params.js';
import { exportChartSvg, svgToPng } from './chart-export.js';
import { icon } from './icons.js';
import { renderLineChart } from './line-chart.js';
import { PLANNED_ALGORITHMS, PLANNED_QUEUES, describeAlgorithm, describeQueue, renderTiles } from './visualizer.js';

// Categorical palette (CSS variables, stepped per theme); a variant's colour follows its
// catalog position, never its rank.
const SERIES_COLORS = [1, 2, 3, 4, 5, 6, 7, 8].map((i) => `var(--series-${i})`);
const FAMILY_META = {
  random: { icon: 'random', name: 'Random' },
  grid: { icon: 'grid', name: 'Grid' },
  complete: { icon: 'complete', name: 'Complete' },
};

const LIMITS = { maxVertices: 5_000_000, maxEdges: 30_000_000, maxPoints: 20, maxRepetitions: 50, maxWeight: 1e9 };
// Exported charts have a fixed size, so the files don't depend on the window.
const EXPORT_CHART_WIDTH = 960;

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
    label: (stat) => `${stat} time per edge, ns / M`,
    unit: 'ns',
    value: (ms, row) => (row.edgeCount > 0 ? (ms * 1e6) / row.edgeCount : NaN),
  },
  normalized: {
    label: (stat) => `${stat} time, ns / (M + N log₂ N)`,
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

function download(name, type, content) {
  const url = URL.createObjectURL(content instanceof Blob ? content : new Blob([content], { type }));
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
    this.algorithmTiles = [];
    this.queueTiles = [];
    this.selectedAlgorithms = new Set();
    this.selectedQueues = new Set();
    this.benchType = 'random';
    this.generators = [{ id: 'random' }, { id: 'grid' }, { id: 'complete' }];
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

    for (const input of this.root.querySelectorAll('input[name="chart-stat"], input[name="chart-measure"], #chart-xlog, #chart-ylog')) {
      input.addEventListener('change', () => this.renderResults());
    }
    this.$('#export-csv').addEventListener('click', () => this.exportCsv());
    this.$('#export-json').addEventListener('click', () => this.exportJson());
    this.$('#export-svg').addEventListener('click', () => this.exportSvg());
    this.$('#export-png').addEventListener('click', () => this.exportPng());
    this.$('#params-export').addEventListener('click', () => this.exportParameters());
    const file = this.$('#params-file');
    this.$('#params-import').addEventListener('click', () => file.click());
    file.addEventListener('change', async () => {
      const [chosen] = file.files;
      file.value = ''; // choosing the same file again must fire `change` again
      if (chosen) await this.importParameters(chosen);
    });

    new ResizeObserver(() => {
      if (!this.root.hidden) this.renderChart();
    }).observe(this.$('#chart'));

    this.renderFamilyTiles();
    this.updatePlan();
  }

  setCatalog(catalog, generators) {
    // Every supported (algorithm, queue) pair is a variant; its colour follows catalog order.
    this.variants = catalog.algorithms.flatMap((algorithm) => {
      const algo = describeAlgorithm(algorithm);
      return algorithm.queues.map((queue) => {
        const q = describeQueue(queue, catalog);
        const name = `${algo.label} ${q.label}`;
        return { key: `${algorithm.id}/${queue}`, algorithm: algorithm.id, queue, label: name, shortLabel: name };
      });
    });
    this.variants.forEach((variant, i) => {
      variant.color = SERIES_COLORS[i % SERIES_COLORS.length];
    });

    // Tiles: implemented algorithms / queues first, then the planned ones (disabled).
    this.algorithmTiles = [
      ...catalog.algorithms.map(describeAlgorithm),
      ...PLANNED_ALGORITHMS.filter((p) => !catalog.algorithms.some((a) => a.id === p.id)),
    ];
    const queueIds = [...new Set(catalog.algorithms.flatMap((a) => a.queues))];
    this.queueTiles = [
      ...queueIds.map((id) => describeQueue(id, catalog)),
      ...PLANNED_QUEUES.filter((p) => !queueIds.includes(p.id)),
    ];
    // A reconnect reloads the catalog; keep the user's selection where it still applies.
    const keep = (previous, ids) => {
      const kept = previous ? ids.filter((id) => previous.has(id)) : [];
      return new Set(kept.length ? kept : ids);
    };
    this.selectedAlgorithms = keep(this.selectedAlgorithms, catalog.algorithms.map((a) => a.id));
    this.selectedQueues = keep(this.selectedQueues, queueIds);
    this.renderVariantTiles();

    this.generators = generators.generators;
    this.renderFamilyTiles();
    this.updatePlan();
  }

  renderVariantTiles() {
    const toggles = (container, items, selected) => {
      container.replaceChildren(
        ...items.map((item) => {
          const button = document.createElement('button');
          button.type = 'button';
          button.className = 'tile';
          button.disabled = Boolean(item.soon);
          button.title = item.soon ? `${item.name}: not implemented yet` : item.title ?? item.name;
          button.setAttribute('aria-pressed', String(selected.has(item.id)));
          button.innerHTML =
            icon(item.icon) +
            `<span class="tile-name">${item.name}</span>` +
            (item.sub ? `<span class="tile-sub">${item.sub}</span>` : '') +
            (item.soon ? '<span class="tile-soon">soon</span>' : '');
          button.addEventListener('click', () => {
            if (selected.has(item.id)) selected.delete(item.id);
            else selected.add(item.id);
            this.renderVariantTiles();
            this.updatePlan();
          });
          return button;
        }),
      );
    };
    toggles(this.$('#bench-algorithms'), this.algorithmTiles, this.selectedAlgorithms);
    toggles(this.$('#bench-queues'), this.queueTiles, this.selectedQueues);
  }

  renderFamilyTiles() {
    const items = this.generators.map((g) => ({
      id: g.id,
      ...(FAMILY_META[g.id] ?? { icon: 'random', name: g.name ?? g.id }),
      title: g.description ?? g.name,
    }));
    renderTiles(this.$('#bench-types'), items, this.benchType, (id) => {
      this.benchType = id;
      this.renderFamilyTiles();
      this.updatePlan();
    });
  }

  setActive(active) {
    if (active) this.renderChart();
  }

  // ------------------------------------------------------------------ plan

  readPlan() {
    const $ = this.$;
    const value = (id) => Number($(id).value);
    const sweep = this.radioValue('sweep', 'size');
    const type = sweep === 'density' ? 'random' : this.benchType;
    const directed = $('#bench-directed').checked;
    const connected = $('#bench-connected').checked;
    const errors = [];

    let points = [];
    if (sweep === 'size') {
      const from = value('#size-from');
      const to = value('#size-to');
      const count = value('#size-points');
      const degree = value('#size-degree');
      if (!(from >= 1 && to >= from)) errors.push('Vertex counts need 1 ≤ N from ≤ N to.');
      if (!(count >= 1 && count <= LIMITS.maxPoints)) errors.push(`Use 1 to ${LIMITS.maxPoints} steps.`);
      if (type === 'random' && !(degree >= 0)) errors.push('Average degree must be non-negative.');
      if (!errors.length) {
        points = spread(from, to, count, this.radioValue('spacing', 'log'), true).map((n) => ({ x: n, n, degree }));
      }
    } else {
      const n = value('#density-n');
      const from = value('#density-from');
      const to = value('#density-to');
      const count = value('#density-points');
      if (!(n >= 1)) errors.push('The vertex count must be at least 1.');
      if (!(from >= 0 && to >= from)) errors.push('Average degrees need 0 ≤ from ≤ to.');
      if (!(count >= 1 && count <= LIMITS.maxPoints)) errors.push(`Use 1 to ${LIMITS.maxPoints} steps.`);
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

    const maxWeight = value('#bench-weight');
    if (!(maxWeight >= 1 && maxWeight <= LIMITS.maxWeight)) {
      errors.push(`The max weight must be 1 to ${compact.format(LIMITS.maxWeight)}.`);
    }
    const repetitions = value('#bench-reps');
    if (!(Number.isInteger(repetitions) && repetitions >= 1 && repetitions <= LIMITS.maxRepetitions)) {
      errors.push(`Repetitions must be 1 to ${LIMITS.maxRepetitions}.`);
    }

    const variants = this.variants.filter(
      (v) => this.selectedAlgorithms.has(v.algorithm) && this.selectedQueues.has(v.queue),
    );
    if (this.variants.length && !variants.length) errors.push('Select at least one algorithm and one heap.');
    if (!this.variants.length) errors.push('Waiting for the backend to list the variants.');

    return {
      sweep,
      type,
      points,
      largest,
      errors,
      repetitions,
      parallel: !$('#bench-sequential').checked,
      variants,
      graph: {
        type,
        directed,
        connected,
        minWeight: 1,
        maxWeight,
        integerWeights: $('#bench-integer').checked,
        seed: value('#bench-seed') || 0,
      },
    };
  }

  updatePlan() {
    const sweep = this.radioValue('sweep', 'size');
    for (const node of this.root.querySelectorAll('[data-sweep]')) node.hidden = node.dataset.sweep !== sweep;
    const type = this.benchType;
    this.$('#bench-type-field').hidden = sweep === 'density';
    this.$('#size-degree-field').hidden = type !== 'random';

    const plan = this.readPlan();
    const summary = this.$('#bench-plan');
    summary.classList.toggle('is-error', plan.errors.length > 0);
    if (plan.errors.length) {
      summary.textContent = plan.errors[0];
    } else {
      const xs = plan.points.map((p) => (plan.sweep === 'size' ? compact.format(p.n) : p.degree)).join(' · ');
      const runs = plan.points.length * plan.variants.length * (plan.repetitions + 1);
      summary.innerHTML =
        `<span class="plan-xs">${plan.sweep === 'size' ? 'N' : 'deg'} = ${xs}</span>` +
        `<span>max N ${compact.format(plan.largest.n)}, M ${compact.format(plan.largest.m)}, W ${compact.format(plan.graph.maxWeight)}</span>` +
        `<span>${full.format(runs)} runs</span>`;
    }
    this.$('#bench-run').disabled = plan.errors.length > 0 || Boolean(this.controller);
  }

  // ------------------------------------------------------------------- run

  async run() {
    const plan = this.readPlan();
    if (plan.errors.length || this.controller) return;

    this.controller = new AbortController();
    this.results = { plan, parameters: this.parameters(), rows: [], startedAt: new Date().toISOString() };
    this.$('#bench-run').disabled = true;
    this.$('#bench-stop').hidden = false;
    const progress = this.$('#bench-progress');
    progress.hidden = false;
    this.setError(null);
    this.renderResults();

    let completed = 0;
    let status = '';
    for (const point of plan.points) {
      const label = plan.sweep === 'size' ? `N = ${full.format(point.n)}` : `degree ${point.degree}`;
      this.setProgress(completed, plan.points.length, `Timing ${label} (${completed + 1} of ${plan.points.length})…`);
      try {
        const response = await api.benchmark(
          {
            graph: { ...plan.graph, averageDegree: point.degree },
            vertexCounts: [point.n],
            repetitions: plan.repetitions,
            threads: plan.parallel ? 0 : 1,
            variants: plan.variants.map(({ algorithm, queue }) => ({ algorithm, queue })),
          },
          this.controller.signal,
        );
        for (const m of response.measurements) {
          this.results.rows.push({ ...m, threads: response.threads, x: point.x, degree: point.degree, key: `${m.algorithm}/${m.queue}` });
        }
        completed++;
        this.renderResults();
      } catch (error) {
        if (error.name === 'AbortError') {
          status = `Stopped after ${completed} of ${plan.points.length} steps.`;
        } else {
          status = `Stopped after ${completed} of ${plan.points.length} steps.`;
          this.setError(`Benchmark failed at ${label}. ${error.message}`);
        }
        break;
      }
    }

    this.setProgress(completed, plan.points.length, status || `Done: ${completed} steps timed.`);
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

  chartOption(name) {
    return this.radioValue(name, { 'chart-stat': 'median', 'chart-measure': 'time' }[name]);
  }

  /** Checked value of a radio group; if none is checked, checks and returns the fallback. */
  radioValue(name, fallback) {
    const checked = this.root.querySelector(`input[name="${name}"]:checked`);
    if (checked) return checked.value;
    const input = this.root.querySelector(`input[name="${name}"][value="${fallback}"]`);
    if (input) input.checked = true;
    return fallback;
  }

  seriesData() {
    if (!this.results) return [];
    const stat = this.chartOption('chart-stat');
    const measure = MEASURES[this.chartOption('chart-measure')];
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
    for (const id of ['#export-csv', '#export-json', '#export-svg', '#export-png']) this.$(id).disabled = !hasRows;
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
    renderLineChart(chart, this.chartConfig());
  }

  chartConfig() {
    const stat = this.chartOption('chart-stat');
    const statName = { median: 'Median', mean: 'Mean', min: 'Minimum' }[stat];
    const measureKey = this.chartOption('chart-measure');
    const measure = MEASURES[measureKey];
    const sweep = this.results.plan.sweep;
    const unit = measure.unit;

    return {
      series: this.seriesData(),
      xLabel: sweep === 'size' ? 'Vertices (N)' : 'Average degree (M / N)',
      yLabel: measure.label(statName),
      xLog: this.$('#chart-xlog').checked,
      yLog: this.$('#chart-ylog').checked,
      formatX: (v) => (sweep === 'size' ? compact.format(v) : significant(v)),
      formatY: significant,
      formatValue: (v) => `${significant(v)} ${unit}`,
      formatTooltipX: (v) => {
        const row = this.results.rows.find((r) => r.x === v);
        const edges = row ? `, M = ${full.format(row.edgeCount)}` : '';
        return sweep === 'size' ? `N = ${full.format(v)}${edges}` : `Degree ${v} (N = ${full.format(row?.vertexCount ?? 0)}${edges})`;
      },
    };
  }

  renderLegend() {
    const legend = this.$('#chart-legend');
    if (!this.results?.rows.length) {
      legend.replaceChildren();
      return;
    }
    const xName = this.results.plan.sweep === 'size' ? 'N' : 'degree';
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
    const sweep = this.results.plan.sweep;

    // Compare variants at the largest x that every variant has reached.
    const shared = [...new Set(this.results.rows.map((r) => r.x))]
      .filter((x) => series.every((s) => s.rows.some((r) => r.x === x)))
      .sort((a, b) => a - b);
    const at = shared[shared.length - 1];
    let head = '';
    let bars = '';
    const chips = [];
    if (at !== undefined) {
      const rows = series.map((s) => ({ s, row: s.rows.find((r) => r.x === at) })).sort((a, b) => a.row.medianMs - b.row.medianMs);
      const fastest = rows[0].row.medianMs;
      const slowest = rows[rows.length - 1].row.medianMs;
      head = `${sweep === 'size' ? `N = ${full.format(at)}` : `deg = ${at}`}, M = ${full.format(rows[0].row.edgeCount)}`;
      bars = rows
        .map(({ s, row }, i) =>
          `<div class="verdict-row" style="--series:${s.color}">` +
          `<span class="series-key"></span><span class="verdict-name">${s.shortLabel}</span>` +
          `<span class="verdict-bar"><span style="width:${(row.medianMs / slowest) * 100}%"></span></span>` +
          `<span class="verdict-ms">${significant(row.medianMs)} ms</span>` +
          `<span class="verdict-ratio">${i === 0 ? 'fastest' : `×${(row.medianMs / fastest).toFixed(2)}`}</span></div>`)
        .join('');
      const [a, b] = rows;
      if (b && a.row.maxMs >= b.row.minMs) {
        chips.push('<span class="chip warn" title="The fastest variant\'s slowest run is slower than the runner-up\'s fastest run. Add repetitions.">ranges overlap</span>');
      }
    }
    if (this.results.rows.some((r) => r.threads > 1)) {
      chips.push('<span class="chip warn" title="Timed in parallel: shared cache and memory bandwidth inflate timings unevenly. Use Sequential for final numbers.">parallel</span>');
    }
    const mismatches = this.results.rows.filter((r) => !r.matchesReference);
    chips.push(mismatches.length
      ? `<span class="chip bad" title="${mismatches.map((r) => `${r.queue} @ ${r.x}`).join(', ')}">${mismatches.length} distance mismatch${mismatches.length > 1 ? 'es' : ''}</span>`
      : '<span class="chip ok" title="Every variant returned the same distances as the reference variant">distances match</span>');

    box.innerHTML =
      `<div class="verdict-head"><h2>Median at the largest common point</h2><span class="verdict-at">${head}</span>${chips.join('')}</div>` +
      `<div class="verdict">${bars}</div>`;
  }

  /** One <tbody> per graph (sweep point): a header row with the graph's size, then one row per variant. */
  renderTable() {
    const table = this.$('#bench-table');
    if (!this.results?.rows.length) {
      table.replaceChildren();
      return;
    }
    const byKey = Object.fromEntries(this.results.plan.variants.map((v) => [v.key, v]));
    const order = Object.fromEntries(this.results.plan.variants.map((v, i) => [v.key, i]));
    const groups = new Map();
    for (const r of this.results.rows) {
      if (!groups.has(r.x)) groups.set(r.x, []);
      groups.get(r.x).push(r);
    }
    const ms = (v) => significant(v);
    const density = this.results.plan.sweep === 'density';

    const bodies = [...groups.entries()]
      .sort((a, b) => a[0] - b[0])
      .map(([, rows]) => {
        rows.sort((a, b) => order[a.key] - order[b.key]);
        const fastest = Math.min(...rows.map((r) => r.medianMs));
        const first = rows[0];
        const graph =
          `<span class="gh-item" title="N: number of vertices"><b>N</b>${full.format(first.vertexCount)}</span>` +
          `<span class="gh-item" title="M: number of edges"><b>M</b>${full.format(first.edgeCount)}</span>` +
          `<span class="gh-item" title="deg: average out-degree, M / N"><b>deg</b>${significant(first.edgeCount / Math.max(1, first.vertexCount))}</span>`;
        const head = `<tr class="group-head"><th scope="rowgroup" colspan="8">${graph}</th></tr>`;
        const body = rows
          .map((r) => {
            const v = byKey[r.key];
            const isFastest = r.medianMs === fastest && rows.length > 1;
            const ratio = rows.length > 1 ? (isFastest ? 'fastest' : `×${(r.medianMs / fastest).toFixed(2)}`) : '';
            return (
              `<tr${isFastest ? ' class="is-fastest"' : ''}><th scope="row"><span class="series-key" style="--series:${v?.color}"></span>${v?.shortLabel ?? r.key}</th>` +
              `<td class="num median">${ms(r.medianMs)}</td><td class="num ratio">${ratio}</td>` +
              `<td class="num">${ms(r.meanMs)}</td><td class="num">${ms(r.minMs)}</td><td class="num">${ms(r.maxMs)}</td>` +
              `<td class="num">${ms(r.stddevMs)}</td>` +
              `<td class="${r.matchesReference ? 'ok' : 'bad'}">${r.matchesReference ? 'match' : 'mismatch'}</td></tr>`
            );
          })
          .join('');
        return `<tbody>${head}${body}</tbody>`;
      })
      .join('');

    table.innerHTML =
      `<caption class="sr-only">Timings grouped by ${density ? 'average degree' : 'graph size'}</caption>` +
      '<thead><tr><th scope="col">Variant</th><th scope="col" class="num">Median ms</th><th scope="col" class="num">vs fastest</th>' +
      '<th scope="col" class="num">Mean</th><th scope="col" class="num">Min</th><th scope="col" class="num">Max</th>' +
      '<th scope="col" class="num">Std dev</th><th scope="col">Distances</th></tr></thead>' +
      bodies;
  }

  exportCsv() {
    if (!this.results) return;
    const header = ['algorithm', 'queue', 'averageDegree', 'vertexCount', 'edgeCount', 'medianMs', 'meanMs', 'minMs', 'maxMs', 'stddevMs', 'matchesReference', 'threads', 'timesMs'];
    const lines = this.results.rows.map((r) =>
      [r.algorithm, r.queue, r.degree, r.vertexCount, r.edgeCount, r.medianMs, r.meanMs, r.minMs, r.maxMs, r.stddevMs, r.matchesReference, r.threads, `"${r.timesMs.join(';')}"`].join(','));
    download(`${this.fileStem()}.csv`, 'text/csv', [header.join(','), ...lines].join('\n'));
  }

  exportJson() {
    if (!this.results) return;
    const { plan, rows, startedAt } = this.results;
    const settings = {
      sweep: plan.sweep,
      graph: plan.graph,
      repetitions: plan.repetitions,
      parallel: plan.parallel,
      points: plan.points.map(({ n, degree }) => ({ vertexCount: n, averageDegree: degree })),
      variants: plan.variants.map(({ algorithm, queue }) => ({ algorithm, queue })),
    };
    // `parameters` makes a results file importable: it reruns the same benchmark.
    const parameters = { ...this.results.parameters, name: this.name(), chart: this.chartSettings() };
    download(`${this.fileStem()}.json`, 'application/json', JSON.stringify({ startedAt, parameters, settings, measurements: rows }, null, 2));
  }

  /** The current chart at a fixed size, as a standalone SVG ({ markup, width, height }). */
  exportableChart() {
    const box = document.createElement('div');
    box.style.cssText = `position: fixed; left: -100000px; top: 0; width: ${EXPORT_CHART_WIDTH}px;`;
    document.body.appendChild(box);
    try {
      renderLineChart(box, this.chartConfig());
      const svg = box.querySelector('svg');
      return svg ? exportChartSvg(svg, this.seriesData()) : null;
    } finally {
      box.remove();
    }
  }

  exportSvg() {
    if (!this.results?.rows.length) return;
    const chart = this.exportableChart();
    if (chart) download(`${this.fileStem()}.svg`, 'image/svg+xml', chart.markup);
  }

  async exportPng() {
    if (!this.results?.rows.length) return;
    const chart = this.exportableChart();
    if (!chart) return;
    try {
      download(`${this.fileStem()}.png`, 'image/png', await svgToPng(chart));
    } catch (error) {
      this.setError(error.message);
    }
  }

  // ------------------------------------------------------------ parameters

  name() {
    return this.$('#bench-name').value.trim();
  }

  fileStem() {
    return fileStem(this.name());
  }

  chartSettings() {
    return {
      statistic: this.chartOption('chart-stat'),
      measure: this.chartOption('chart-measure'),
      xLog: this.$('#chart-xlog').checked,
      yLog: this.$('#chart-ylog').checked,
    };
  }

  /** Every setting of the form, in the parameter file format (bench-params.js). */
  parameters() {
    const $ = this.$;
    const value = (id) => Number($(id).value);
    const inTileOrder = (tiles, selected) => [
      ...tiles.filter((t) => selected.has(t.id)).map((t) => t.id),
      ...[...selected].filter((id) => !tiles.some((t) => t.id === id)),
    ];
    return {
      format: PARAMETERS_FORMAT,
      version: PARAMETERS_VERSION,
      name: this.name(),
      sweep: this.radioValue('sweep', 'size'),
      size: {
        from: value('#size-from'),
        to: value('#size-to'),
        steps: value('#size-points'),
        spacing: this.radioValue('spacing', 'log'),
        averageDegree: value('#size-degree'),
      },
      density: {
        vertexCount: value('#density-n'),
        from: value('#density-from'),
        to: value('#density-to'),
        steps: value('#density-points'),
      },
      graph: {
        type: this.benchType,
        integerWeights: $('#bench-integer').checked,
        directed: $('#bench-directed').checked,
        connected: $('#bench-connected').checked,
        minWeight: 1,
        maxWeight: value('#bench-weight'),
        seed: value('#bench-seed') || 0,
      },
      algorithms: inTileOrder(this.algorithmTiles, this.selectedAlgorithms),
      queues: inTileOrder(this.queueTiles, this.selectedQueues),
      repetitions: value('#bench-reps'),
      timing: $('#bench-sequential').checked ? 'sequential' : 'parallel',
      chart: this.chartSettings(),
    };
  }

  exportParameters() {
    download(`${this.fileStem()}.params.json`, 'application/json', `${JSON.stringify(this.parameters(), null, 2)}\n`);
  }

  async importParameters(file) {
    try {
      const parameters = parseParameters(await file.text());
      // A file without a name is named after itself.
      if (!parameters.name) parameters.name = file.name.replace(/(\.params)?\.json$/i, '');
      const skipped = this.applyParameters(parameters);
      this.setError(skipped.length ? `Imported ${file.name}, but skipped ${skipped.join('; ')}.` : null);
    } catch (error) {
      this.setError(`Could not import ${file.name}. ${error.message}`);
    }
  }

  /**
   * Fills the form from parsed parameters; fields that are undefined keep their current value.
   * Returns what could not be applied (ids the backend catalog doesn't know).
   */
  applyParameters(p) {
    const $ = this.$;
    const setValue = (id, v) => {
      if (v === undefined) return;
      const input = $(id);
      input.value = v;
      // Range sliders update their readouts on `input`.
      if (input.type === 'range') input.dispatchEvent(new Event('input'));
    };
    const setChecked = (id, v) => {
      if (v !== undefined) $(id).checked = v;
    };
    const setRadio = (name, v) => {
      const input = v === undefined ? null : this.root.querySelector(`input[name="${name}"][value="${v}"]`);
      if (input) input.checked = true;
    };

    if (p.name !== undefined) $('#bench-name').value = p.name;
    setRadio('sweep', p.sweep);
    setValue('#size-from', p.size.from);
    setValue('#size-to', p.size.to);
    setValue('#size-points', p.size.steps);
    setRadio('spacing', p.size.spacing);
    setValue('#size-degree', p.size.averageDegree);
    setValue('#density-n', p.density.vertexCount);
    setValue('#density-from', p.density.from);
    setValue('#density-to', p.density.to);
    setValue('#density-points', p.density.steps);

    const skipped = [];
    if (p.graph.type !== undefined) {
      if (this.generators.some((g) => g.id === p.graph.type)) this.benchType = p.graph.type;
      else skipped.push(`unknown graph family "${p.graph.type}"`);
    }
    setChecked('#bench-integer', p.graph.integerWeights);
    setChecked('#bench-directed', p.graph.directed);
    setChecked('#bench-connected', p.graph.connected);
    setValue('#bench-weight', p.graph.maxWeight);
    if (p.graph.minWeight !== undefined && p.graph.minWeight !== 1) {
      skipped.push(`minimum weight ${p.graph.minWeight} (weights now start at 1)`);
    }
    setValue('#bench-seed', p.graph.seed);

    // Before the catalog arrives every id is kept; setCatalog then drops the unknown ones.
    const known = (tiles, ids, kind) => {
      if (!tiles.length) return ids;
      const unknown = ids.filter((id) => !tiles.some((t) => t.id === id && !t.soon));
      if (unknown.length) skipped.push(`unknown ${kind} ${unknown.join(', ')}`);
      return ids.filter((id) => !unknown.includes(id));
    };
    if (p.algorithms) this.selectedAlgorithms = new Set(known(this.algorithmTiles, p.algorithms, 'algorithms'));
    if (p.queues) this.selectedQueues = new Set(known(this.queueTiles, p.queues, 'heaps'));
    setValue('#bench-reps', p.repetitions);
    setChecked('#bench-sequential', p.timing === undefined ? undefined : p.timing === 'sequential');

    setRadio('chart-stat', p.chart.statistic);
    setRadio('chart-measure', p.chart.measure);
    setChecked('#chart-xlog', p.chart.xLog);
    setChecked('#chart-ylog', p.chart.yLog);

    this.renderFamilyTiles();
    this.renderVariantTiles();
    this.updatePlan();
    this.renderResults();
    return skipped;
  }
}
