// SVG rendering of the editable graph, plus pointer interaction for the editing tools.

import { WORLD } from './layout.js';
import { formatNumber } from './trace.js';

const NS = 'http://www.w3.org/2000/svg';
const PARALLEL_GAP = 44;

function svgEl(tag, attrs = {}, parent = null) {
  const node = document.createElementNS(NS, tag);
  for (const [key, value] of Object.entries(attrs)) node.setAttribute(key, value);
  if (parent) parent.appendChild(node);
  return node;
}

function closestIndex(target, attr) {
  const node = target?.closest?.(`[${attr}]`);
  return node ? Number(node.getAttribute(attr)) : null;
}

export class GraphCanvas {
  /**
   * hooks: onSetSource(v), onHover(v | null), onEdited()
   */
  constructor(wrap, model, hooks) {
    this.wrap = wrap;
    this.svg = wrap.querySelector('svg');
    this.editor = wrap.querySelector('.weight-editor');
    this.model = model;
    this.hooks = hooks;

    this.tool = 'move';
    this.state = null;
    this.source = 0;
    this.pathEdges = new Set();
    this.pathVertices = new Set();
    this.hover = null;
    this.drag = null;
    this.link = null;
    this.editing = null;
    this.lastWeight = 5;

    this.svg.setAttribute('viewBox', `0 0 ${WORLD.width} ${WORLD.height}`);
    this.svg.setAttribute('preserveAspectRatio', 'xMidYMid meet');
    this.buildScaffold();

    // World units per screen pixel (≥ 1). Labels and vertices are multiplied by it so they
    // stay readable when the canvas is narrower than the world box.
    this.zoom = 1;
    new ResizeObserver(() => {
      const { width, height } = this.wrap.getBoundingClientRect();
      if (!width || !height) return;
      const scale = Math.min(width / WORLD.width, height / WORLD.height);
      const zoom = Math.min(2.2, Math.max(1, 1 / scale));
      if (Math.abs(zoom - this.zoom) < 0.05) return;
      this.zoom = zoom;
      this.svg.style.setProperty('--k', zoom.toFixed(3));
      this.rebuild();
    }).observe(this.wrap);

    model.addEventListener('change', (event) => {
      if (event.detail.kind === 'position') this.layoutGeometry();
      else this.rebuild();
    });

    this.svg.addEventListener('pointerdown', (e) => this.onPointerDown(e));
    this.svg.addEventListener('pointermove', (e) => this.onPointerMove(e));
    this.svg.addEventListener('pointerup', (e) => this.onPointerUp(e));
    this.svg.addEventListener('pointercancel', () => this.cancelGesture());
    this.svg.addEventListener('pointerleave', () => this.setHover(null));
    this.svg.addEventListener('dblclick', (e) => this.onDoubleClick(e));

    this.editor.addEventListener('keydown', (e) => {
      if (e.key === 'Enter') {
        e.preventDefault();
        this.commitWeight();
      } else if (e.key === 'Escape') {
        e.preventDefault();
        this.closeEditor();
      }
      e.stopPropagation();
    });
    this.editor.addEventListener('blur', () => this.commitWeight());

    this.rebuild();
  }

  buildScaffold() {
    const defs = svgEl('defs', {}, this.svg);
    for (const name of ['default', 'tree', 'active', 'relaxed', 'path']) {
      const marker = svgEl(
        'marker',
        {
          id: `arrow-${name}`,
          viewBox: '0 0 10 10',
          refX: '9',
          refY: '5',
          markerWidth: '11',
          markerHeight: '11',
          markerUnits: 'userSpaceOnUse',
          orient: 'auto-start-reverse',
          class: `arrow arrow-${name}`,
        },
        defs,
      );
      svgEl('path', { d: 'M0,1 L10,5 L0,9 z' }, marker);
    }
    this.gEdges = svgEl('g', { class: 'layer-edges' }, this.svg);
    this.gLabels = svgEl('g', { class: 'layer-labels' }, this.svg);
    this.gVertices = svgEl('g', { class: 'layer-vertices' }, this.svg);
    this.gOverlay = svgEl('g', { class: 'layer-overlay' }, this.svg);
    this.rubber = svgEl('line', { class: 'rubber' }, this.gOverlay);
    this.rubber.style.display = 'none';
  }

  radius() {
    const n = this.model.n;
    const base = n <= 20 ? 18 : n <= 45 ? 14 : n <= 90 ? 11 : 8;
    return base * Math.min(this.zoom ?? 1, 1.6);
  }

  setTool(tool) {
    this.cancelGesture();
    this.tool = tool;
    this.wrap.dataset.tool = tool;
  }

  setState(state, source) {
    this.state = state;
    this.source = source;
    this.applyState();
  }

  setPath(vertices, edges) {
    this.pathVertices = vertices;
    this.pathEdges = edges;
    this.applyState();
  }

  // ---------------------------------------------------------------- rendering

  rebuild() {
    this.closeEditor(false);
    this.gEdges.replaceChildren();
    this.gLabels.replaceChildren();
    this.gVertices.replaceChildren();

    const showWeights = this.model.edges.length <= 220;
    this.edgeEls = this.model.edges.map((edge, i) => {
      const g = svgEl('g', { class: 'edge', 'data-e': i }, this.gEdges);
      const hit = svgEl('path', { class: 'hit' }, g);
      const line = svgEl('path', { class: 'line' }, g);
      const label = svgEl('text', { class: 'weight', 'data-e': i }, this.gLabels);
      label.textContent = formatNumber(edge.weight);
      if (!showWeights) label.style.display = 'none';
      return { g, hit, line, label };
    });

    const r = this.radius();
    const showIds = r / (this.zoom ?? 1) >= 9;
    this.vertexEls = this.model.vertices.map((_, i) => {
      const g = svgEl('g', { class: 'vertex', 'data-v': i }, this.gVertices);
      const ring = svgEl('circle', { class: 'ring', r: r + 5 }, g);
      const body = svgEl('circle', { class: 'body', r }, g);
      const id = svgEl('text', { class: 'id', 'font-size': Math.round(r * 0.85) }, g);
      id.textContent = i;
      if (!showIds) id.style.display = 'none';
      const dist = svgEl('text', { class: 'dist', y: -(r + 9 * (this.zoom ?? 1)) }, g);
      return { g, ring, body, id, dist };
    });

    this.layoutGeometry();
    this.applyState();
  }

  layoutGeometry() {
    const { vertices, edges } = this.model;
    const r = this.radius();

    // Edges sharing an unordered vertex pair fan out around the straight line.
    const groups = new Map();
    edges.forEach((edge, i) => {
      const key = `${Math.min(edge.from, edge.to)}-${Math.max(edge.from, edge.to)}`;
      if (!groups.has(key)) groups.set(key, []);
      groups.get(key).push(i);
    });

    this.labelPos = new Array(edges.length);
    for (const members of groups.values()) {
      members.forEach((i, slot) => {
        const edge = edges[i];
        const a = vertices[Math.min(edge.from, edge.to)];
        const b = vertices[Math.max(edge.from, edge.to)];
        const len = Math.hypot(b.x - a.x, b.y - a.y) || 1;
        const nx = -(b.y - a.y) / len;
        const ny = (b.x - a.x) / len;
        const offset = (slot - (members.length - 1) / 2) * PARALLEL_GAP;

        const p0 = vertices[edge.from];
        const p2 = vertices[edge.to];
        const c = { x: (p0.x + p2.x) / 2 + nx * offset, y: (p0.y + p2.y) / 2 + ny * offset };

        const start = this.trim(p0, c, r + 1);
        const end = this.trim(p2, c, this.model.directed ? r + 3 : r + 1);
        const d = `M${start.x},${start.y} Q${c.x},${c.y} ${end.x},${end.y}`;
        const { hit, line, label } = this.edgeEls[i];
        hit.setAttribute('d', d);
        line.setAttribute('d', d);

        const mid = {
          x: 0.25 * p0.x + 0.5 * c.x + 0.25 * p2.x,
          y: 0.25 * p0.y + 0.5 * c.y + 0.25 * p2.y,
        };
        this.labelPos[i] = mid;
        label.setAttribute('x', mid.x);
        label.setAttribute('y', mid.y);
      });
    }

    vertices.forEach((v, i) => {
      this.vertexEls[i].g.setAttribute('transform', `translate(${v.x},${v.y})`);
    });
  }

  /** Moves point p towards c by distance d (to start/end edges at the vertex rim). */
  trim(p, c, d) {
    const len = Math.hypot(c.x - p.x, c.y - p.y);
    if (len < 1e-6) return p;
    return { x: p.x + ((c.x - p.x) / len) * d, y: p.y + ((c.y - p.y) / len) * d };
  }

  applyState() {
    const s = this.state;
    const { edges, directed } = this.model;
    const n = this.model.n;

    // Shortest-path tree: the edge used to reach each vertex.
    const treeEdges = new Set();
    let activeEdge = -1;
    if (s) {
      for (let v = 0; v < n; v++) {
        const u = s.pred[v];
        if (u === null || u === undefined || u >= n) continue;
        const hint = s.dist[v] !== null && s.dist[u] !== null ? s.dist[v] - s.dist[u] : undefined;
        const index = this.model.findEdge(u, v, hint);
        if (index >= 0) treeEdges.add(index);
      }
      if (s.edge && s.edge.from < n && s.edge.to < n) {
        activeEdge = this.model.findEdge(s.edge.from, s.edge.to, s.edge.weight);
      }
    }

    this.edgeEls.forEach(({ g, line }, i) => {
      const classes = ['edge'];
      let marker = 'default';
      if (treeEdges.has(i)) {
        classes.push('is-tree');
        marker = 'tree';
      }
      if (this.pathEdges.has(i)) {
        classes.push('on-path');
        marker = 'path';
      }
      if (i === activeEdge) {
        classes.push(`is-${s.edge.status}`);
        marker = s.edge.status === 'relaxed' ? 'relaxed' : 'active';
      }
      g.setAttribute('class', classes.join(' '));
      if (directed) line.setAttribute('marker-end', `url(#arrow-${marker})`);
      else line.removeAttribute('marker-end');
      // Direction of the active edge in an undirected graph follows the algorithm.
      if (!directed && i === activeEdge && edges[i].from !== s.edge.from) {
        line.setAttribute('marker-start', 'url(#arrow-active)');
      } else {
        line.removeAttribute('marker-start');
      }
    });

    this.vertexEls.forEach(({ g, dist }, i) => {
      const classes = ['vertex'];
      if (i === this.source) classes.push('is-source');
      if (s) {
        if (i === s.current) classes.push('is-current');
        else if (s.extracted[i]) classes.push('is-settled');
        else if (s.queue.has(i)) classes.push('is-queued');
        if (s.finished && s.dist[i] === null) classes.push('is-unreachable');
        if (i === s.distChanged) classes.push('dist-changed');
        dist.textContent = formatNumber(s.dist[i]);
      } else {
        dist.textContent = '';
      }
      if (this.pathVertices.has(i)) classes.push('on-path');
      if (this.hover === i) classes.push('is-hover');
      g.setAttribute('class', classes.join(' '));
    });
  }

  // -------------------------------------------------------------- interaction

  toWorld(event) {
    const point = new DOMPoint(event.clientX, event.clientY).matrixTransform(
      this.svg.getScreenCTM().inverse(),
    );
    return {
      x: Math.min(WORLD.width - 12, Math.max(12, point.x)),
      y: Math.min(WORLD.height - 12, Math.max(12, point.y)),
    };
  }

  vertexAt(clientX, clientY) {
    const target = document.elementFromPoint(clientX, clientY);
    return this.svg.contains(target) ? closestIndex(target, 'data-v') : null;
  }

  setHover(v) {
    if (this.hover === v) return;
    this.hover = v;
    this.applyState();
    this.hooks.onHover(v);
  }

  onPointerDown(event) {
    if (event.button !== 0) return;
    if (this.editing !== null) this.commitWeight();
    const v = closestIndex(event.target, 'data-v');
    const e = closestIndex(event.target, 'data-e');
    const p = this.toWorld(event);

    switch (this.tool) {
      case 'move':
        if (v !== null) {
          const pos = this.model.vertices[v];
          this.drag = { v, dx: p.x - pos.x, dy: p.y - pos.y, moved: false };
          this.svg.setPointerCapture(event.pointerId);
        }
        break;
      case 'vertex':
        if (v === null && e === null) {
          this.model.addVertex(p.x, p.y);
          this.hooks.onEdited();
        }
        break;
      case 'edge':
        if (v !== null) {
          this.link = { from: v };
          const pos = this.model.vertices[v];
          this.rubber.setAttribute('x1', pos.x);
          this.rubber.setAttribute('y1', pos.y);
          this.rubber.setAttribute('x2', p.x);
          this.rubber.setAttribute('y2', p.y);
          this.rubber.style.display = '';
          this.svg.setPointerCapture(event.pointerId);
        }
        break;
      case 'delete':
        if (v !== null) {
          this.hover = null;
          this.model.removeVertex(v);
          this.hooks.onEdited();
        } else if (e !== null) {
          this.model.removeEdge(e);
          this.hooks.onEdited();
        }
        break;
      default:
        break;
    }
    if (this.drag || this.link) event.preventDefault();
  }

  onPointerMove(event) {
    if (this.drag) {
      const p = this.toWorld(event);
      this.drag.moved = true;
      this.model.moveVertex(this.drag.v, p.x - this.drag.dx, p.y - this.drag.dy);
      return;
    }
    if (this.link) {
      const p = this.toWorld(event);
      this.rubber.setAttribute('x2', p.x);
      this.rubber.setAttribute('y2', p.y);
      const target = this.vertexAt(event.clientX, event.clientY);
      this.setHover(target !== this.link.from ? target : null);
      return;
    }
    this.setHover(closestIndex(event.target, 'data-v'));
  }

  onPointerUp(event) {
    if (this.drag) {
      this.drag = null;
      return;
    }
    if (!this.link) return;

    const from = this.link.from;
    this.cancelGesture();
    const target = this.vertexAt(event.clientX, event.clientY);
    let index = -1;
    if (target !== null && target !== from) {
      index = this.model.addEdge(from, target, this.lastWeight);
    } else if (target === null) {
      const p = this.toWorld(event);
      const origin = this.model.vertices[from];
      if (Math.hypot(p.x - origin.x, p.y - origin.y) > this.radius() * 3) {
        const created = this.model.addVertex(p.x, p.y);
        index = this.model.addEdge(from, created, this.lastWeight);
      }
    }
    if (index >= 0) {
      this.hooks.onEdited();
      this.editWeight(index);
    }
  }

  onDoubleClick(event) {
    // Pointer capture from the preceding press retargets the event to the <svg>, so hit-test.
    const target = document.elementFromPoint(event.clientX, event.clientY);
    if (!this.svg.contains(target)) return;
    const v = closestIndex(target, 'data-v');
    const e = closestIndex(target, 'data-e');
    if (this.tool !== 'move' && this.tool !== 'edge') return;
    if (v !== null) this.hooks.onSetSource(v);
    else if (e !== null) this.editWeight(e);
  }

  cancelGesture() {
    this.drag = null;
    this.link = null;
    this.rubber.style.display = 'none';
  }

  // ------------------------------------------------------------ weight editor

  editWeight(index) {
    const pos = this.labelPos[index];
    if (!pos) return;
    const screen = new DOMPoint(pos.x, pos.y).matrixTransform(this.svg.getScreenCTM());
    const box = this.wrap.getBoundingClientRect();
    this.editing = index;
    this.editor.value = formatNumber(this.model.edges[index].weight);
    this.editor.style.left = `${screen.x - box.left}px`;
    this.editor.style.top = `${screen.y - box.top}px`;
    this.editor.hidden = false;
    this.editor.removeAttribute('aria-invalid');
    this.editor.focus();
    this.editor.select();
  }

  commitWeight() {
    if (this.editing === null) return;
    const weight = Number(this.editor.value.replace(',', '.'));
    if (!this.editor.value.trim() || !Number.isFinite(weight) || weight < 0) {
      this.editor.setAttribute('aria-invalid', 'true');
      this.hooks.onWeightError?.('Edge weights must be non-negative numbers.');
      this.closeEditor();
      return;
    }
    const index = this.editing;
    this.closeEditor();
    this.lastWeight = weight;
    if (this.model.edges[index] && this.model.edges[index].weight !== weight) {
      this.model.setWeight(index, weight);
      this.hooks.onEdited();
    }
  }

  closeEditor() {
    if (this.editing === null) return;
    this.editing = null;
    this.editor.hidden = true;
  }
}
