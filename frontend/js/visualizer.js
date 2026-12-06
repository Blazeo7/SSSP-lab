// "Visualize" view: graph editor, algorithm settings, playback of the simulation trace.

import { api } from './api.js';
import { GraphCanvas } from './graph-canvas.js';
import { GraphModel } from './graph-model.js';
import { icon } from './icons.js';
import { layoutFor } from './layout.js';
import { DuanTracer, describeDuan } from './duan-trace.js';
import { Tracer, describe, formatNumber } from './trace.js';

const MAX_VERTICES = 150;
const RESIMULATE_DELAY_MS = 120;

// Display metadata for known catalog ids. Anything else falls back to the catalog name.
// `label` builds variant names such as "Dijkstra Binary" or "Duan Custom Binary".
// N = vertices, M = edges, always upper case.
export const ALGORITHM_META = {
  dijkstra: { icon: 'dijkstra', name: 'Dijkstra', label: 'Dijkstra', sub: 'O(M + N log N)' },
  duan: { icon: 'bolt', name: 'Duan et al.', label: 'Duan', sub: 'O(M log<sup>2/3</sup> N)' },
};
export const QUEUE_META = {
  binary_heap: { icon: 'heap', name: 'Binary', label: 'Binary', sub: 'Boost' },
  fibonacci_heap: { icon: 'fibonacci', name: 'Fibonacci', label: 'Fibonacci', sub: 'Boost' },
  custom_binary_heap: { icon: 'cpu', name: 'Binary', label: 'Custom Binary', sub: 'Custom' },
};
// Planned but not yet in the backend; shown disabled until the catalog lists them.
export const PLANNED_ALGORITHMS = [];
export const PLANNED_QUEUES = [];
const GENERATOR_META = {
  random: { icon: 'random', name: 'Random' },
  grid: { icon: 'grid', name: 'Grid' },
  complete: { icon: 'complete', name: 'Complete' },
};

const EXAMPLE = {
  directed: true,
  positions: [
    { x: 110, y: 320 },
    { x: 370, y: 140 },
    { x: 370, y: 500 },
    { x: 630, y: 140 },
    { x: 630, y: 500 },
    { x: 890, y: 320 },
  ],
  edges: [
    { from: 0, to: 1, weight: 10 },
    { from: 0, to: 2, weight: 3 },
    { from: 2, to: 1, weight: 4 },
    { from: 1, to: 3, weight: 2 },
    { from: 2, to: 4, weight: 8 },
    { from: 1, to: 4, weight: 9 },
    { from: 4, to: 3, weight: 1 },
    { from: 3, to: 5, weight: 7 },
    { from: 4, to: 5, weight: 6 },
  ],
};

const TOOL_HINTS = {
  move: 'Click a vertex or edge for actions. Drag to move, scroll to zoom.',
  vertex: 'Click empty space to add a vertex.',
  edge: 'Drag or click from one vertex to another. Right-click cancels.',
  delete: 'Click a vertex or edge to delete it.',
};
const TOOL_KEYS = { v: 'move', a: 'vertex', e: 'edge', d: 'delete' };

/** Renders a radio group of icon tiles. items: [{ id, icon, name, sub?, soon?, title? }] */
export function renderTiles(container, items, selected, onSelect) {
  container.replaceChildren(
    ...items.map((item) => {
      const button = document.createElement('button');
      button.type = 'button';
      button.className = 'tile';
      button.setAttribute('role', 'radio');
      button.setAttribute('aria-checked', String(item.id === selected));
      button.dataset.value = item.id;
      button.title = item.soon ? `${item.name}: not implemented yet` : item.title ?? item.name;
      button.disabled = Boolean(item.soon);
      button.innerHTML =
        icon(item.icon) +
        `<span class="tile-name">${item.name}</span>` +
        (item.sub ? `<span class="tile-sub">${item.sub}</span>` : '') +
        (item.soon ? '<span class="tile-soon">soon</span>' : '');
      button.addEventListener('click', () => onSelect(item.id));
      return button;
    }),
  );
}

export function describeAlgorithm(entry) {
  return { id: entry.id, ...(ALGORITHM_META[entry.id] ?? { icon: 'dijkstra', name: entry.name, label: entry.name }), title: entry.name };
}

export function describeQueue(id, catalog) {
  const name = catalog.queues.find((q) => q.id === id)?.name ?? id;
  const short = name.replace(/\s*\(.*\)\s*$/, '');
  const meta = QUEUE_META[id] ?? { icon: 'cpu', name: short, label: short, sub: name.match(/\((.*)\)/)?.[1] ?? '' };
  return { id, ...meta, title: name };
}

export class Visualizer {
  constructor(root) {
    this.root = root;
    this.$ = (selector) => root.querySelector(selector);

    this.model = new GraphModel();
    this.source = 0;
    this.algorithm = null;
    this.queue = null;
    this.genType = 'random';
    // Duan parameters for the visualizer: small k and t give several recursion levels on small graphs.
    this.duan = { k: 2, t: 1 };
    this.speed = 2;
    this.simulation = null;
    this.tracer = null;
    this.stale = false;
    this.step = 0;
    this.resetStep = true;
    this.playing = false;
    this.simSeq = 0;
    this.hoverVertex = null;
    this.active = true;

    this.canvas = new GraphCanvas(this.$('.canvas-card'), this.model, {
      onSetSource: (v) => this.setSource(v),
      onHover: (v) => {
        this.hoverVertex = v;
        this.updatePath();
      },
      requestTool: (tool) => this.setTool(tool),
      onMessage: (text) => this.showMessage(text, true),
    });

    // Undo snapshots also carry the source vertex, so undoing a deletion restores it.
    this.model.snapshotExtra = () => ({ source: this.source });
    this.model.addEventListener('change', (event) => {
      const { kind, restored } = event.detail;
      if (restored && Number.isInteger(restored.source)) this.source = restored.source;
      if (kind === 'structure') this.onStructureChange();
    });
    this.model.addEventListener('history', () => this.renderHistoryButtons());

    this.bindControls();
    this.renderGeneratorTiles([{ id: 'random' }, { id: 'grid' }, { id: 'complete' }]);
    this.setTool('move');
    this.loadExample();
    this.model.resetHistory();
  }

  // ------------------------------------------------------------------ setup

  bindControls() {
    const $ = this.$;

    $('#gen-reseed').addEventListener('click', () => {
      $('#gen-seed').value = Math.floor(Math.random() * 100000);
    });
    $('#gen-form').addEventListener('submit', (e) => {
      e.preventDefault();
      this.generate();
    });
    $('#gen-example').addEventListener('click', () => this.loadExample());

    for (const button of this.root.querySelectorAll('[data-tool]')) {
      button.addEventListener('click', () => this.setTool(button.dataset.tool));
    }
    $('#graph-directed').addEventListener('change', (e) => this.model.setDirected(e.target.checked));
    $('#graph-relayout').addEventListener('click', () => this.canvas.autoLayout(true));
    $('#graph-undo').addEventListener('click', () => this.model.undo());
    $('#graph-redo').addEventListener('click', () => this.model.redo());
    $('#graph-fit').addEventListener('click', () => this.canvas.fit());
    $('#graph-clear').addEventListener('click', () => {
      this.pause();
      this.model.clear();
    });
    for (const name of ['k', 't']) {
      $(`#duan-${name}`).addEventListener('input', (e) => {
        this.duan[name] = Number(e.target.value);
        this.resetStep = true;
        this.simulate();
      });
    }
    $('#hud-toggle').addEventListener('click', () => {
      const card = this.$('.canvas-card');
      const open = card.classList.toggle('hud-open');
      $('#hud-toggle').setAttribute('aria-pressed', String(open));
    });

    $('#play-first').addEventListener('click', () => this.seek(0));
    $('#play-back').addEventListener('click', () => this.seek(this.step - 1));
    $('#play-toggle').addEventListener('click', () => this.togglePlay());
    $('#play-forward').addEventListener('click', () => this.seek(this.step + 1));
    $('#play-last').addEventListener('click', () => this.seek(this.total()));
    $('#step-range').addEventListener('input', (e) => {
      this.pause();
      this.seek(Number(e.target.value));
    });
    for (const button of this.root.querySelectorAll('[data-speed]')) {
      button.addEventListener('click', () => {
        this.speed = Number(button.dataset.speed);
        for (const b of this.root.querySelectorAll('[data-speed]')) {
          b.setAttribute('aria-pressed', String(b === button));
        }
      });
    }

    $('#dist-body').addEventListener('pointerover', (e) => {
      const row = e.target.closest('tr[data-v]');
      this.hoverVertex = row ? Number(row.dataset.v) : null;
      this.updatePath();
    });
    $('#dist-body').addEventListener('pointerleave', () => {
      this.hoverVertex = null;
      this.updatePath();
    });
    $('#dist-body').addEventListener('dblclick', (e) => {
      const row = e.target.closest('tr[data-v]');
      if (row) this.setSource(Number(row.dataset.v));
    });

    document.addEventListener('keydown', (e) => this.onKey(e));
  }

  setCatalog(catalog, generators) {
    this.catalog = catalog;
    const traceable = catalog.algorithms.filter((a) => a.traceable);
    if (!traceable.some((a) => a.id === this.algorithm)) this.algorithm = traceable[0]?.id ?? null;
    this.renderAlgorithmTiles();
    this.renderQueueTiles();
    this.renderGeneratorTiles(generators.generators);
    this.simulate();
  }

  renderAlgorithmTiles() {
    // Benchmark-only algorithms (no step trace yet) show as "soon" tiles here.
    const items = this.catalog.algorithms.map((a) => ({ ...describeAlgorithm(a), soon: !a.traceable }));
    for (const planned of PLANNED_ALGORITHMS) {
      if (items.length < 2 && !items.some((i) => i.id === planned.id)) items.push(planned);
    }
    renderTiles(this.$('#vis-algorithms'), items, this.algorithm, (id) => {
      this.algorithm = id;
      this.renderAlgorithmTiles();
      this.renderQueueTiles();
      this.resetStep = true;
      this.simulate();
    });
    this.$('#vis-params').hidden = this.algorithm !== 'duan';
  }

  renderQueueTiles() {
    const algorithm = this.catalog.algorithms.find((a) => a.id === this.algorithm);
    const ids = algorithm?.queues ?? [];
    if (!ids.includes(this.queue)) this.queue = ids[0] ?? null;
    const items = ids.map((id) => describeQueue(id, this.catalog));
    for (const planned of PLANNED_QUEUES) {
      if (items.length < 3 && !items.some((i) => i.id === planned.id)) items.push(planned);
    }
    renderTiles(this.$('#vis-queues'), items, this.queue, (id) => {
      this.queue = id;
      this.renderQueueTiles();
      this.simulate();
    });
    this.renderSubtitle();
  }

  renderGeneratorTiles(generators) {
    const items = generators.map((g) => ({
      id: g.id,
      ...(GENERATOR_META[g.id] ?? { icon: 'random', name: g.name ?? g.id }),
      title: g.description ?? g.name,
    }));
    if (!items.some((i) => i.id === this.genType)) this.genType = items[0]?.id;
    renderTiles(this.$('#gen-types'), items, this.genType, (id) => {
      this.genType = id;
      this.renderGeneratorTiles(generators);
    });
    this.$('#gen-degree-field').hidden = this.genType !== 'random';
  }

  renderSubtitle() {
    const algorithm = this.catalog?.algorithms.find((a) => a.id === this.algorithm);
    const algo = algorithm ? describeAlgorithm(algorithm).name : '…';
    const queue = this.queue && this.catalog ? describeQueue(this.queue, this.catalog) : null;
    document.getElementById('vis-subtitle').textContent = queue ? `${algo} / ${queue.name} heap (${queue.sub})` : algo;
  }

  setActive(active) {
    this.active = active;
    if (!active) this.pause();
  }

  // ---------------------------------------------------------------- graph

  loadExample() {
    this.pause();
    this.resetStep = true;
    this.source = 0;
    this.model.load({ directed: EXAMPLE.directed, edges: EXAMPLE.edges }, EXAMPLE.positions);
  }

  async generate() {
    const $ = this.$;
    const n = Number($('#gen-n').value);
    if (!Number.isInteger(n) || n < 1 || n > MAX_VERTICES) {
      this.showMessage(`Vertices: 1 to ${MAX_VERTICES}.`, true);
      return;
    }
    const seed = Number($('#gen-seed').value) || 0;
    const config = {
      type: this.genType,
      vertexCount: n,
      averageDegree: Number($('#gen-degree').value),
      directed: this.model.directed,
      connected: true,
      minWeight: Number($('#gen-min').value),
      maxWeight: Number($('#gen-max').value),
      integerWeights: true,
      seed,
    };

    const button = $('#gen-submit');
    button.disabled = true;
    try {
      const graph = await api.generate(config);
      this.pause();
      this.resetStep = true;
      this.source = 0;
      this.model.load(graph, layoutFor(this.genType, graph.vertexCount, graph.edges, seed + 1));
      if (this.genType === 'random') this.canvas.autoLayout(false, false);
    } catch (error) {
      this.showMessage(error.message, true);
    } finally {
      button.disabled = false;
    }
  }

  setSource(v) {
    if (v < 0 || v >= this.model.n || v === this.source) return;
    this.pause();
    this.source = v;
    this.resetStep = true;
    this.simulate();
  }

  setTool(tool) {
    this.canvas.setTool(tool);
    for (const button of this.root.querySelectorAll('[data-tool]')) {
      button.setAttribute('aria-pressed', String(button.dataset.tool === tool));
    }
    this.$('#canvas-hint').textContent = TOOL_HINTS[tool];
  }

  onStructureChange() {
    const n = this.model.n;
    if (this.source >= n) this.source = Math.max(0, n - 1);
    this.$('#stat-v').textContent = String(n);
    this.$('#stat-e').textContent = String(this.model.edges.length);
    this.$('#canvas-empty').hidden = n > 0;
    this.$('#graph-directed').checked = this.model.directed;

    // The old trace no longer matches the graph; draw the plain graph until the new one arrives.
    this.stale = true;
    this.render();
    clearTimeout(this.simTimer);
    this.simTimer = setTimeout(() => this.simulate(), RESIMULATE_DELAY_MS);
  }

  // ------------------------------------------------------------ simulation

  async simulate() {
    clearTimeout(this.simTimer);
    const seq = ++this.simSeq;
    if (this.model.n === 0) {
      this.simulation = null;
      this.tracer = null;
      this.stale = false;
      this.step = 0;
      this.render();
      return;
    }
    if (!this.catalog || !this.algorithm || !this.queue) return;

    const body = {
      algorithm: this.algorithm,
      queue: this.queue,
      source: this.source,
      graph: this.model.toApi(),
    };
    if (this.algorithm === 'duan') body.parameters = { ...this.duan };

    try {
      const result = await api.simulate(body);
      if (seq !== this.simSeq) return;
      const wasAtEnd = this.simulation && this.step === this.simulation.stepCount;
      this.simulation = result;
      const TraceReplay = result.algorithm === 'duan' ? DuanTracer : Tracer;
      this.tracer = new TraceReplay(body.graph.vertexCount, result.steps);
      this.stale = false;
      if (this.resetStep) this.step = 0;
      else if (wasAtEnd) this.step = result.stepCount;
      else this.step = Math.min(this.step, result.stepCount);
      this.resetStep = false;
      this.message = null;
      this.render();
    } catch (error) {
      if (seq !== this.simSeq) return;
      this.pause();
      this.simulation = null;
      this.tracer = null;
      this.stale = false;
      this.render();
      this.showMessage(error.message, true);
    }
  }

  total() {
    return this.simulation?.stepCount ?? 0;
  }

  currentState() {
    if (!this.tracer || this.stale) return null;
    return this.tracer.at(this.step);
  }

  // -------------------------------------------------------------- playback

  seek(step) {
    const clamped = Math.max(0, Math.min(this.total(), step));
    if (clamped === this.step) return;
    this.step = clamped;
    this.render();
  }

  togglePlay() {
    if (this.playing) this.pause();
    else this.play();
  }

  play() {
    if (!this.simulation || this.stale) return;
    if (this.step >= this.total()) this.step = 0;
    this.playing = true;
    this.lastTick = performance.now();
    this.carry = 0;
    const tick = (now) => {
      if (!this.playing) return;
      this.carry += ((now - this.lastTick) / 1000) * this.speed;
      this.lastTick = now;
      const advance = Math.floor(this.carry);
      if (advance > 0) {
        this.carry -= advance;
        this.step = Math.min(this.total(), this.step + advance);
        this.render();
      }
      if (this.step >= this.total()) {
        this.pause();
        return;
      }
      this.frame = requestAnimationFrame(tick);
    };
    this.frame = requestAnimationFrame(tick);
    this.renderTransport();
  }

  pause() {
    this.playing = false;
    cancelAnimationFrame(this.frame);
    this.renderTransport();
  }

  renderHistoryButtons() {
    this.$('#graph-undo').disabled = !this.model.canUndo;
    this.$('#graph-redo').disabled = !this.model.canRedo;
  }

  onKey(event) {
    if (!this.active) return;
    const tag = event.target.tagName;
    if (tag === 'INPUT' || tag === 'SELECT' || tag === 'TEXTAREA') return;

    // Ctrl+Z undo, Ctrl+Shift+Z / Ctrl+Y redo (Cmd on macOS).
    if ((event.ctrlKey || event.metaKey) && !event.altKey) {
      const key = event.key.toLowerCase();
      if (key === 'z' && !event.shiftKey) this.model.undo();
      else if ((key === 'z' && event.shiftKey) || key === 'y') this.model.redo();
      else return;
      event.preventDefault();
      return;
    }
    if (event.altKey) return;

    const key = event.key;
    if (TOOL_KEYS[key.toLowerCase()]) {
      this.setTool(TOOL_KEYS[key.toLowerCase()]);
    } else if (key === ' ' && tag !== 'BUTTON') {
      this.togglePlay();
    } else if (key === 'ArrowRight') {
      this.pause();
      this.seek(this.step + 1);
    } else if (key === 'ArrowLeft') {
      this.pause();
      this.seek(this.step - 1);
    } else if (key === 'Home') {
      this.seek(0);
    } else if (key === 'End') {
      this.seek(this.total());
    } else if (key === 'Delete' || key === 'Backspace') {
      if (!this.canvas.deleteSelected()) return;
    } else if (key === 'Escape') {
      if (this.canvas.link) this.canvas.cancelLink();
      else if (this.canvas.selected) this.canvas.select(null);
      else this.setTool('move');
    } else {
      return;
    }
    event.preventDefault();
  }

  // -------------------------------------------------------------- render

  showMessage(text, isError = false) {
    this.message = { text, isError };
    this.renderNarration(this.currentState());
  }

  updatePath() {
    const state = this.currentState();
    const vertices = new Set();
    const edges = new Set();
    let v = this.hoverVertex;
    if (state && v !== null && v < this.model.n && state.dist[v] !== null) {
      let guard = this.model.n;
      while (v !== null && guard-- > 0) {
        vertices.add(v);
        const u = state.pred[v];
        if (u === null || u === undefined) break;
        const index = this.model.findEdge(u, v, state.dist[v] - state.dist[u]);
        if (index >= 0) edges.add(index);
        v = u;
      }
    }
    this.canvas.setPath(vertices, edges);
    for (const row of this.$('#dist-body').children) {
      row.classList.toggle('on-path', vertices.has(Number(row.dataset.v)));
    }
  }

  /** Whether the shown simulation is Duan's (its state has call frames). */
  isDuan() {
    return this.simulation?.algorithm === 'duan';
  }

  render() {
    const state = this.currentState();
    this.$('.canvas-card').dataset.algorithm = this.isDuan() ? 'duan' : 'dijkstra';
    this.canvas.setState(state, this.source);
    this.renderCalls(state);
    this.renderQueue(state);
    this.renderDistances(state);
    this.renderTransport();
    this.renderNarration(state);
    this.updatePath();
  }

  renderTransport() {
    const $ = this.$;
    const total = this.total();
    const ready = Boolean(this.simulation) && !this.stale;
    const range = $('#step-range');
    range.max = String(total);
    range.value = String(this.step);
    range.disabled = !ready;
    range.style.setProperty('--fill', total ? `${(this.step / total) * 100}%` : '0%');
    $('#step-pos').textContent = String(this.step);
    $('#step-total').textContent = String(total);
    $('#play-first').disabled = !ready || this.step === 0;
    $('#play-back').disabled = !ready || this.step === 0;
    $('#play-forward').disabled = !ready || this.step >= total;
    $('#play-last').disabled = !ready || this.step >= total;
    const toggle = $('#play-toggle');
    toggle.disabled = !ready;
    const label = this.playing ? 'Pause' : 'Play';
    if (toggle.dataset.state !== label) {
      toggle.dataset.state = label;
      toggle.innerHTML = icon(this.playing ? 'pause' : 'play');
      toggle.title = `${label} (Space)`;
      toggle.setAttribute('aria-label', label);
    }
  }

  renderNarration(state) {
    let tag = '';
    let kind = 'muted';
    let text = '';
    if (this.message) {
      tag = this.message.isError ? 'Error' : 'Note';
      kind = this.message.isError ? 'error' : 'muted';
      text = this.message.text;
      this.message = null;
    } else if (this.model.n === 0) {
      tag = 'Empty';
      text = 'add vertices or generate a graph';
    } else if (!this.simulation || this.stale) {
      tag = 'Wait';
      text = this.catalog ? 'running…' : 'waiting for the backend…';
    } else if (this.step === 0) {
      tag = 'Ready';
      kind = 'source';
      text = `${this.simulation.stepCount} steps from source ${this.source}`;
    } else {
      const describeStep = this.isDuan() ? describeDuan : describe;
      ({ tag, kind, text } = describeStep(this.simulation.steps[this.step - 1], state));
    }
    const tagNode = this.$('#narration-tag');
    tagNode.textContent = tag;
    tagNode.dataset.kind = kind;
    this.$('#narration-text').textContent = text;
  }

  renderCalls(state) {
    const section = this.$('#calls-section');
    section.hidden = !this.isDuan();
    if (section.hidden) {
      this.$('#pq-title').textContent = 'Queue';
      return;
    }
    const params = state?.params;
    this.$('#calls-params').textContent = params ? `k ${params.k} · t ${params.t} · L ${params.levels}` : '';

    const frames = state?.frames ?? [];
    const items = frames.map((frame, i) => {
      const li = document.createElement('li');
      if (i === frames.length - 1) li.classList.add('is-active');
      const bound = frame.bound === null ? '∞' : formatNumber(frame.bound);
      const name = frame.level === 0 ? 'base' : `L${frame.level}`;
      const used = frame.budget === null ? frame.completed : `${frame.completed}/${frame.budget}`;
      const details = [`S {${frame.sources.join(', ')}}`];
      if (frame.pivots) details.push(`<span class="pv">P {${[...frame.pivots].join(', ')}}</span>${frame.overflow ? ' (all)' : ''}`);
      if (frame.reached) details.push(`|W| ${frame.reached.size}`);
      if (frame.batch && frame.level > 0) {
        details.push(`batch {${frame.batch.join(', ')}} < ${frame.batchBound === null ? '∞' : formatNumber(frame.batchBound)}`);
      }
      li.title = `${name}: bound B, sources S, completed U / budget`;
      li.innerHTML =
        `<span class="call-level">${name}</span>` +
        `<span class="call-bound">B &lt; ${bound}</span>` +
        `<span class="call-meta">U <b>${used}</b></span>` +
        `<span class="call-detail">${details.join(' · ')}</span>`;
      return li;
    });
    if (items.length === 0) {
      const li = document.createElement('li');
      li.className = 'call-idle';
      li.innerHTML = `<span class="call-level">–</span><span class="call-bound">${state?.finished ? 'done' : 'not started'}</span><span></span>`;
      items.push(li);
    }
    const listNode = this.$('#calls-list');
    listNode.replaceChildren(...items);
    listNode.scrollTop = listNode.scrollHeight; // keep the active (innermost) call in view
  }

  renderQueue(state) {
    const list = this.$('#pq-list');
    const empty = this.$('#pq-empty');
    if (!state) {
      list.replaceChildren();
      this.$('#pq-count').textContent = '0';
      empty.hidden = false;
      empty.textContent = '–';
      return;
    }

    const entries = [...state.queue.entries()].sort((a, b) => a[1] - b[1] || a[0] - b[0]);
    if (this.isDuan()) {
      const frame = state.frames[state.frames.length - 1];
      this.$('#pq-title').textContent = !frame ? 'D' : frame.level === 0 ? 'Heap (base)' : `D (L${frame.level})`;
    }
    this.$('#pq-count').textContent = String(entries.length);
    empty.hidden = entries.length > 0;
    empty.textContent = 'empty';

    const limit = 40;
    const items = entries.slice(0, limit).map(([vertex, key], i) => {
      const li = document.createElement('li');
      if (i === 0) li.classList.add('is-min');
      const changed = state.queueChange?.vertex === vertex || state.queueChange?.vertices?.has(vertex);
      const change = changed ? state.queueChange.kind : null;
      if (change) li.classList.add('is-changed');
      if (change) li.title = change === 'insert' ? 'inserted' : 'key decreased';
      li.innerHTML =
        `<span class="pq-vertex">${vertex}</span><span class="pq-key">${formatNumber(key)}</span>` +
        (change === 'decrease' ? '<span class="pq-note">↓</span>' : change === 'insert' ? '<span class="pq-note">+</span>' : '');
      return li;
    });
    if (entries.length > limit) {
      const li = document.createElement('li');
      li.className = 'pq-more';
      li.textContent = `+${entries.length - limit}`;
      items.push(li);
    }
    list.replaceChildren(...items);
  }

  renderDistances(state) {
    const rows = [];
    for (let v = 0; v < this.model.n; v++) {
      const tr = document.createElement('tr');
      tr.dataset.v = v;
      const classes = [];
      if (v === this.source) classes.push('is-source');
      if (state) {
        if (v === state.current) classes.push('is-current');
        else if (state.extracted[v]) classes.push('is-settled');
        else if (state.queue.has(v)) classes.push('is-queued');
        if (v === state.distChanged) classes.push('dist-changed');
      }
      tr.className = classes.join(' ');
      const d = state ? formatNumber(state.dist[v]) : '–';
      const p = state && state.pred[v] !== null ? state.pred[v] : '–';
      tr.innerHTML = `<th scope="row"><span class="swatch"></span>${v}</th><td>${d}</td><td>${p}</td>`;
      rows.push(tr);
    }
    this.$('#dist-body').replaceChildren(...rows);
  }
}
