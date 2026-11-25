// "Visualize" view: graph editor, algorithm settings, playback of the simulation trace.

import { api } from './api.js';
import { GraphCanvas } from './graph-canvas.js';
import { GraphModel } from './graph-model.js';
import { forceLayout, layoutFor } from './layout.js';
import { Tracer, describe, formatNumber } from './trace.js';

const MAX_VERTICES = 150;
const RESIMULATE_DELAY_MS = 120;

// A small directed example with a few relaxations and one decrease-key per vertex,
// laid out so that no edges cross.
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
  move: 'Drag a vertex to move it. Double-click a vertex to start from it, or a weight to change it.',
  vertex: 'Click empty space to add a vertex.',
  edge: 'Drag from one vertex to another to connect them. Release on empty space to create a new vertex there.',
  delete: 'Click a vertex or an edge to delete it.',
};

const TOOL_KEYS = { v: 'move', a: 'vertex', e: 'edge', d: 'delete' };

export class Visualizer {
  constructor(root) {
    this.root = root;
    this.$ = (selector) => root.querySelector(selector);

    this.model = new GraphModel();
    this.source = 0;
    this.simulation = null;
    this.tracer = null;
    this.stale = false;
    this.step = 0;
    this.resetStep = true;
    this.playing = false;
    this.simSeq = 0;
    this.hoverVertex = null;
    this.active = true;

    this.canvas = new GraphCanvas(this.$('.canvas-wrap'), this.model, {
      onSetSource: (v) => this.setSource(v),
      onHover: (v) => {
        this.hoverVertex = v;
        this.updatePath();
      },
      onEdited: () => {},
      onWeightError: (message) => this.showMessage(message, true),
    });

    this.model.addEventListener('change', (event) => {
      if (event.detail.kind !== 'structure') return;
      this.onStructureChange();
    });

    this.bindControls();
    this.setTool('move');
    this.loadExample();
  }

  // ------------------------------------------------------------------ setup

  bindControls() {
    const $ = this.$;

    $('#vis-algorithm').addEventListener('change', () => {
      this.fillQueues();
      this.resetStep = true;
      this.simulate();
    });
    $('#vis-queue').addEventListener('change', () => this.simulate());
    $('#vis-source').addEventListener('change', (e) => this.setSource(Number(e.target.value)));

    $('#gen-type').addEventListener('change', () => this.syncGeneratorFields());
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
    $('#graph-relayout').addEventListener('click', () => {
      this.model.setPositions(forceLayout(this.model.n, this.model.edges, Date.now() % 1000));
    });
    $('#graph-clear').addEventListener('click', () => {
      this.pause();
      this.model.clear();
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

    $('#dist-body').addEventListener('pointerover', (e) => {
      const row = e.target.closest('tr[data-v]');
      this.hoverVertex = row ? Number(row.dataset.v) : null;
      this.updatePath();
    });
    $('#dist-body').addEventListener('pointerleave', () => {
      this.hoverVertex = null;
      this.updatePath();
    });

    document.addEventListener('keydown', (e) => this.onKey(e));
  }

  setCatalog(catalog, generators) {
    this.catalog = catalog;
    const algorithm = this.$('#vis-algorithm');
    algorithm.replaceChildren(
      ...catalog.algorithms.map((a) => new Option(a.name, a.id)),
    );
    this.fillQueues();

    const type = this.$('#gen-type');
    const previous = type.value;
    type.replaceChildren(...generators.generators.map((g) => new Option(g.name, g.id)));
    if (previous && [...type.options].some((o) => o.value === previous)) type.value = previous;
    this.generatorInfo = Object.fromEntries(generators.generators.map((g) => [g.id, g]));
    this.syncGeneratorFields();
    this.simulate();
  }

  fillQueues() {
    if (!this.catalog) return;
    const algorithm = this.catalog.algorithms.find((a) => a.id === this.$('#vis-algorithm').value);
    const select = this.$('#vis-queue');
    const previous = select.value;
    const names = Object.fromEntries(this.catalog.queues.map((q) => [q.id, q.name]));
    select.replaceChildren(
      ...(algorithm?.queues ?? []).map((id) => {
        const name = names[id] ?? id;
        const option = new Option(name.replace(/\s*\(.*\)\s*$/, ''), id);
        option.title = name;
        return option;
      }),
    );
    if ([...select.options].some((o) => o.value === previous)) select.value = previous;
  }

  syncGeneratorFields() {
    const type = this.$('#gen-type').value;
    this.$('#gen-degree-field').hidden = type !== 'random';
    this.$('#gen-description').textContent = this.generatorInfo?.[type]?.description ?? '';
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
    this.$('#graph-directed').checked = EXAMPLE.directed;
    this.model.load({ directed: EXAMPLE.directed, edges: EXAMPLE.edges }, EXAMPLE.positions);
  }

  async generate() {
    const $ = this.$;
    const n = Number($('#gen-n').value);
    if (!Number.isInteger(n) || n < 1 || n > MAX_VERTICES) {
      this.showMessage(`Choose between 1 and ${MAX_VERTICES} vertices; larger graphs are unreadable on screen.`, true);
      return;
    }
    const type = $('#gen-type').value || 'random';
    const seed = Number($('#gen-seed').value) || 0;
    const config = {
      type,
      vertexCount: n,
      averageDegree: Number($('#gen-degree').value),
      directed: $('#graph-directed').checked,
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
      this.model.load(graph, layoutFor(type, graph.vertexCount, graph.edges, seed + 1));
    } catch (error) {
      this.showMessage(error.message, true);
    } finally {
      button.disabled = false;
    }
  }

  setSource(v) {
    if (v < 0 || v >= this.model.n || v === this.source) return;
    this.source = v;
    this.$('#vis-source').value = String(v);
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

    const select = this.$('#vis-source');
    const options = [];
    for (let v = 0; v < n; v++) options.push(new Option(`Vertex ${v}`, v));
    select.replaceChildren(...options);
    select.value = String(this.source);
    select.disabled = n === 0;

    this.$('#graph-stats').textContent = n === 0
      ? 'Empty graph'
      : `${n} ${n === 1 ? 'vertex' : 'vertices'}, ${this.model.edges.length} ${this.model.edges.length === 1 ? 'edge' : 'edges'}`;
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
    if (!this.catalog) return;

    const body = {
      algorithm: this.$('#vis-algorithm').value,
      queue: this.$('#vis-queue').value,
      source: this.source,
      graph: this.model.toApi(),
    };

    try {
      const result = await api.simulate(body);
      if (seq !== this.simSeq) return;
      const wasAtEnd = this.simulation && this.step === this.simulation.stepCount;
      this.simulation = result;
      this.tracer = new Tracer(body.graph.vertexCount, result.steps);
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
      this.showMessage(`Simulation failed. ${error.message}`, true);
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
      const rate = Number(this.$('#play-speed').value);
      this.carry += ((now - this.lastTick) / 1000) * rate;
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
    this.renderTransport?.();
  }

  onKey(event) {
    if (!this.active || event.ctrlKey || event.metaKey || event.altKey) return;
    const tag = event.target.tagName;
    if (tag === 'INPUT' || tag === 'SELECT' || tag === 'TEXTAREA') return;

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
    } else if (key === 'Escape') {
      this.setTool('move');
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

  render() {
    const state = this.currentState();
    this.canvas.setState(state, this.source);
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
    toggle.textContent = this.playing ? 'Pause' : this.step >= total && total > 0 ? 'Replay' : 'Play';
    toggle.setAttribute('aria-pressed', String(this.playing));
  }

  renderNarration(state) {
    const node = this.$('#narration');
    node.classList.remove('is-error');
    if (this.message) {
      node.textContent = this.message.text;
      node.classList.toggle('is-error', this.message.isError);
      this.message = null;
      return;
    }
    if (this.model.n === 0) {
      node.textContent = 'The graph is empty. Add vertices with the Add vertex tool, or generate a graph.';
    } else if (!this.simulation || this.stale) {
      node.textContent = this.catalog ? 'Running the algorithm…' : 'Waiting for the backend…';
    } else if (this.step === 0) {
      node.textContent = `${this.simulation.stepCount} steps recorded. Press Play or step forward to begin.`;
    } else {
      node.textContent = describe(this.simulation.steps[this.step - 1], state);
    }
  }

  renderQueue(state) {
    const list = this.$('#pq-list');
    const count = this.$('#pq-count');
    if (!state) {
      list.replaceChildren();
      count.textContent = '';
      this.$('#pq-empty').hidden = false;
      this.$('#pq-empty').textContent = 'Not started.';
      return;
    }

    const entries = [...state.queue.entries()].sort((a, b) => a[1] - b[1] || a[0] - b[0]);
    count.textContent = String(entries.length);
    this.$('#pq-empty').hidden = entries.length > 0;
    this.$('#pq-empty').textContent = state.finished ? 'Empty. All reachable vertices are settled.' : 'Empty.';

    const limit = 40;
    const items = entries.slice(0, limit).map(([vertex, key], i) => {
      const li = document.createElement('li');
      if (i === 0) li.classList.add('is-min');
      const change = state.queueChange?.vertex === vertex ? state.queueChange.kind : null;
      if (change) li.classList.add(`is-${change}`);
      li.innerHTML = `<span class="pq-vertex">${vertex}</span><span class="pq-key">${formatNumber(key)}</span>`;
      if (change) {
        const note = document.createElement('span');
        note.className = 'pq-note';
        note.textContent = change === 'insert' ? 'inserted' : 'key decreased';
        li.appendChild(note);
      }
      return li;
    });
    if (entries.length > limit) {
      const li = document.createElement('li');
      li.className = 'pq-more';
      li.textContent = `${entries.length - limit} more`;
      items.push(li);
    }
    list.replaceChildren(...items);
  }

  renderDistances(state) {
    const body = this.$('#dist-body');
    const rows = [];
    for (let v = 0; v < this.model.n; v++) {
      const tr = document.createElement('tr');
      tr.dataset.v = v;
      let status = 'Unvisited';
      if (state) {
        if (v === state.current) {
          tr.className = 'is-current';
          status = 'Current';
        } else if (state.extracted[v]) {
          tr.className = 'is-settled';
          status = 'Settled';
        } else if (state.queue.has(v)) {
          tr.className = 'is-queued';
          status = 'In queue';
        }
        if (state.finished && state.dist[v] === null) status = 'Unreachable';
        if (v === state.distChanged) tr.classList.add('dist-changed');
      }
      const d = state ? formatNumber(state.dist[v]) : '';
      const p = state && state.pred[v] !== null ? state.pred[v] : '';
      tr.innerHTML = `<th scope="row"><span class="swatch"></span>${v}${v === this.source ? ' <span class="tag">source</span>' : ''}</th><td>${d}</td><td>${p}</td><td class="status">${status}</td>`;
      rows.push(tr);
    }
    body.replaceChildren(...rows);
  }
}
