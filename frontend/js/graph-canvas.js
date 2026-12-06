// Cytoscape.js rendering of the editable graph, plus the editing tools and the
// per-element action popover. `cytoscape` is a global from vendor/cytoscape.min.js.

import { icon } from './icons.js';
import { formatNumber } from './trace.js';

/* global cytoscape */

// Model coordinates (layout.js world, 1000 wide) are scaled into Cytoscape space so that
// vertices and labels are comfortably sized at zoom ≈ 1.
const SCALE = 0.6;
const toCy = (p) => ({ x: p.x * SCALE, y: p.y * SCALE });

function cssVar(name) {
  return getComputedStyle(document.documentElement).getPropertyValue(name).trim();
}

export class GraphCanvas {
  /**
   * hooks: onSetSource(v), onHover(v | null), requestTool(tool), onMessage(text)
   */
  constructor(wrap, model, hooks) {
    this.wrap = wrap;
    this.model = model;
    this.hooks = hooks;
    this.actions = wrap.querySelector('.element-actions');
    this.editor = wrap.querySelector('.weight-editor');

    this.tool = 'move';
    this.state = null;
    this.source = 0;
    this.pathVertices = new Set();
    this.pathEdges = new Set();
    this.hover = null;
    this.hoverEdge = null;
    this.selected = null; // { kind: 'vertex' | 'edge', index }
    this.link = null; // { from, moved, pending, target }
    this.editing = null;
    this.lastWeight = 5;
    this.r = 18;
    this.syncing = false;

    this.cy = cytoscape({
      container: wrap.querySelector('.cy'),
      layout: { name: 'preset' },
      style: this.stylesheet(),
      minZoom: 0.15,
      maxZoom: 4,
      boxSelectionEnabled: false,
      autounselectify: true,
    });

    model.addEventListener('change', (event) => {
      const { kind, fit } = event.detail;
      if (kind === 'position') this.syncPositions(fit);
      else this.rebuild(fit);
    });

    this.bindCyEvents();
    this.bindEditor();
    this.bindWheelZoom();
    this.rebuild(true);

    // The container changes size with the window, the HUD toggle and view switches.
    let pending = 0;
    new ResizeObserver(() => {
      cancelAnimationFrame(pending);
      pending = requestAnimationFrame(() => {
        if (!this.cy.container().offsetWidth) return;
        this.cy.resize();
        this.fit();
        this.positionActions();
      });
    }).observe(this.cy.container());
  }

  /**
   * Cytoscape's wheel zoom scales with the raw delta: a touchpad tick (~10 px) barely moves,
   * a mouse notch (~100 px) jumps ×2.5. Clamp each event and use a fixed gain instead, so a
   * touchpad tick zooms ≈×1.08 and a mouse notch ≈×1.38. Captured on the wrapper so the
   * event never reaches Cytoscape's own handler; pinch-zoom on touch screens is untouched.
   */
  bindWheelZoom() {
    const container = this.cy.container();
    this.wrap.addEventListener('wheel', (e) => {
      if (!container.contains(e.target)) return;
      e.preventDefault();
      e.stopPropagation();
      const px = e.deltaMode === 1 ? e.deltaY * 16 : e.deltaMode === 2 ? e.deltaY * 400 : e.deltaY;
      const step = Math.max(-40, Math.min(40, px));
      const box = container.getBoundingClientRect();
      this.cy.zoom({
        level: this.cy.zoom() * Math.exp(-step * 0.008),
        renderedPosition: { x: e.clientX - box.left, y: e.clientY - box.top },
      });
    }, { capture: true, passive: false });
  }

  // ---------------------------------------------------------------- style

  stylesheet() {
    const c = {
      surface: cssVar('--canvas'),
      node: cssVar('--node'),
      nodeLine: cssVar('--node-line'),
      text: cssVar('--text'),
      text2: cssVar('--text-2'),
      edge: cssVar('--edge'),
      queued: cssVar('--queued'),
      queuedFill: cssVar('--queued-fill'),
      current: cssVar('--current'),
      currentInk: cssVar('--current-ink'),
      settled: cssVar('--red'),
      settledFill: cssVar('--settled-fill'),
      source: cssVar('--source'),
      frontier: cssVar('--frontier'),
      frontierFill: cssVar('--frontier-fill'),
      path: cssVar('--path'),
      muted: cssVar('--text-3'),
      mono: cssVar('--mono'),
      badge: cssVar('--badge'),
    };
    return [
      {
        selector: 'node.vertex',
        style: {
          width: 36,
          height: 36,
          'background-color': c.node,
          'border-width': 2.5,
          'border-color': c.nodeLine,
          label: 'data(label)',
          color: c.text,
          'font-family': c.mono,
          'font-weight': 700,
          'font-size': 15,
          'text-valign': 'center',
          'text-halign': 'center',
          'transition-property': 'background-color, border-color, color',
          'transition-duration': 140,
        },
      },
      { selector: 'node.vertex.queued', style: { 'border-color': c.queued, 'background-color': c.queuedFill, color: c.queued } },
      // Duan: sources of the active call (dashed) and the pivots among them (filled).
      // Before `current` and `settled`, so those still win.
      { selector: 'node.vertex.frontier', style: { 'border-color': c.frontier, 'border-style': 'dashed', 'border-width': 3 } },
      { selector: 'node.vertex.pivot', style: { 'border-color': c.frontier, 'border-style': 'solid', 'border-width': 4, 'background-color': c.frontierFill } },
      {
        selector: 'node.vertex.current',
        style: {
          'border-color': c.current, 'background-color': c.current, color: c.currentInk,
          'underlay-color': c.current, 'underlay-opacity': 0.28, 'underlay-padding': 9, 'underlay-shape': 'ellipse',
        },
      },
      { selector: 'node.vertex.settled', style: { 'border-color': c.settled, 'background-color': c.settledFill, color: c.text } },
      { selector: 'node.vertex.unreachable', style: { opacity: 0.35 } },
      {
        selector: 'node.vertex.source',
        style: {
          'border-color': c.source, 'border-width': 4,
          'underlay-color': c.source, 'underlay-opacity': 0.25, 'underlay-padding': 7, 'underlay-shape': 'ellipse',
        },
      },
      { selector: 'node.vertex.on-path', style: { 'border-color': c.path, 'border-width': 4 } },
      { selector: 'node.vertex.source.on-path', style: { 'border-color': c.source } },
      { selector: 'node.vertex.hover', style: { 'border-width': 4 } },
      {
        selector: 'node.vertex.picked',
        style: { 'overlay-color': c.text, 'overlay-opacity': 0.14, 'overlay-padding': 7, 'overlay-shape': 'ellipse' },
      },
      { selector: 'node.vertex.link-target', style: { 'border-color': c.text, 'border-width': 4 } },

      {
        selector: 'node.badge',
        style: {
          shape: 'round-rectangle',
          width: 'data(w)',
          height: 16,
          'background-color': c.badge,
          'border-width': 1,
          'border-color': c.edge,
          label: 'data(label)',
          color: c.text2,
          'font-family': c.mono,
          'font-size': 11,
          'font-weight': 600,
          'text-valign': 'center',
          'text-halign': 'center',
          events: 'no',
        },
      },
      { selector: 'node.badge.empty', style: { display: 'none' } },
      { selector: 'node.badge.final', style: { color: c.text, 'border-color': c.settled } },
      { selector: 'node.badge.changed', style: { color: c.current, 'border-color': c.current } },

      {
        selector: 'edge',
        style: {
          width: 1.6,
          'line-color': c.edge,
          'curve-style': 'bezier',
          'control-point-step-size': 46,
          label: 'data(label)',
          'font-family': c.mono,
          'font-size': 11,
          color: c.text2,
          'text-background-color': c.surface,
          'text-background-opacity': 1,
          'text-background-padding': 2,
          'text-background-shape': 'round-rectangle',
          'arrow-scale': 1.05,
          'target-arrow-color': c.edge,
          'source-arrow-color': c.edge,
        },
      },
      { selector: 'edge.directed', style: { 'target-arrow-shape': 'triangle' } },
      { selector: 'edge.tree', style: { width: 3.2, 'line-color': c.settled, 'target-arrow-color': c.settled, color: c.text } },
      {
        selector: 'edge.on-path',
        style: {
          width: 4.5, 'line-color': c.path, 'target-arrow-color': c.path, color: c.text,
          'underlay-color': c.settled, 'underlay-opacity': 0.4, 'underlay-padding': 4,
        },
      },
      {
        selector: 'edge.examined',
        style: {
          width: 3, 'line-color': c.current, 'target-arrow-color': c.current, 'source-arrow-color': c.current,
          'line-style': 'dashed', 'line-dash-pattern': [7, 4], color: c.current,
        },
      },
      {
        selector: 'edge.relaxed',
        style: {
          width: 4.2, 'line-color': c.current, 'target-arrow-color': c.current, 'source-arrow-color': c.current, color: c.current,
          'underlay-color': c.current, 'underlay-opacity': 0.25, 'underlay-padding': 4,
        },
      },
      {
        selector: 'edge.rejected',
        style: {
          width: 2, 'line-color': c.muted, 'target-arrow-color': c.muted, 'source-arrow-color': c.muted,
          'line-style': 'dashed', 'line-dash-pattern': [2, 5],
        },
      },
      { selector: 'edge.arrow-fwd', style: { 'target-arrow-shape': 'triangle' } },
      { selector: 'edge.arrow-back', style: { 'source-arrow-shape': 'triangle' } },
      { selector: 'edge.picked', style: { 'overlay-color': c.text, 'overlay-opacity': 0.14, 'overlay-padding': 5 } },
      { selector: 'edge.hover-delete', style: { 'line-color': c.settled, 'line-style': 'dashed', 'target-arrow-color': c.settled } },
      { selector: 'node.vertex.hover-delete', style: { 'border-color': c.settled, 'border-style': 'dashed' } },

      { selector: 'node.ghost', style: { width: 1, height: 1, opacity: 0, events: 'no' } },
      {
        selector: 'edge.ghost-edge',
        style: {
          width: 2, 'line-color': c.text2, 'line-style': 'dashed', 'target-arrow-shape': 'none',
          label: '', events: 'no', 'curve-style': 'straight',
        },
      },
    ];
  }

  /** Re-reads the CSS variables, e.g. after a theme switch. */
  refreshTheme() {
    this.cy.style(this.stylesheet());
    this.applySizes();
    this.applyState();
  }

  radius() {
    const n = this.model.n;
    return n <= 30 ? 18 : n <= 70 ? 14 : 11;
  }

  applySizes() {
    const r = this.radius();
    this.r = r;
    this.cy.style()
      .selector('node.vertex')
      .style({ width: 2 * r, height: 2 * r, 'font-size': Math.round(r * 0.85) })
      .update();
  }

  // -------------------------------------------------------------- rebuild

  rebuild(fit = false) {
    this.closeEditor();
    this.cancelLink();
    if (this.selected) {
      const count = this.selected.kind === 'vertex' ? this.model.n : this.model.edges.length;
      if (fit || this.selected.index >= count) this.selected = null;
    }
    if (this.hover !== null && this.hover >= this.model.n) this.hover = null;
    this.hoverEdge = null;

    const r = this.radius();
    const elements = [];
    this.model.vertices.forEach((p, i) => {
      const c = toCy(p);
      elements.push({ group: 'nodes', data: { id: `n${i}`, v: i, label: String(i) }, position: c, classes: 'vertex' });
      elements.push({
        group: 'nodes',
        data: { id: `d${i}`, v: i, label: '', w: 16 },
        position: { x: c.x, y: c.y + r + 14 },
        classes: 'badge empty',
        grabbable: false,
        selectable: false,
      });
    });
    this.model.edges.forEach((e, i) => {
      elements.push({
        group: 'edges',
        data: { id: `e${i}`, e: i, source: `n${e.from}`, target: `n${e.to}`, label: formatNumber(e.weight) },
      });
    });

    this.syncing = true;
    this.cy.batch(() => {
      this.cy.elements().remove();
      this.cy.add(elements);
    });
    this.syncing = false;
    this.applySizes();
    this.applyState();
    if (fit) this.fit();
    this.renderActions();
  }

  syncPositions(fit) {
    this.syncing = true;
    this.cy.batch(() => {
      this.model.vertices.forEach((p, i) => this.cy.getElementById(`n${i}`).position(toCy(p)));
    });
    this.syncing = false;
    if (fit) this.fit();
  }

  /**
   * Force-directed placement with Cytoscape's CoSE layout; positions flow back into the model.
   * randomize = false refines the current positions (deterministic), true starts afresh.
   */
  autoLayout(randomize = false, record = true) {
    if (this.model.n < 2) return;
    if (record) this.model.checkpoint();
    const vertices = this.cy.nodes('.vertex');
    this.cy.layout({
      name: 'cose',
      eles: vertices.union(this.cy.edges()),
      animate: false,
      randomize,
      fit: false,
      nodeDimensionsIncludeLabels: false,
      idealEdgeLength: () => 50,
      nodeRepulsion: () => 90000,
      nodeOverlap: 40,
      edgeElasticity: () => 120,
      gravity: 1.2,
      componentSpacing: 90,
      numIter: 1500,
    }).run();
    this.fit();
  }

  fit() {
    if (this.model.n === 0) {
      this.cy.reset();
      return;
    }
    const box = this.cy.nodes().boundingBox();
    const width = this.cy.width();
    const height = this.cy.height();
    const pad = { top: 64, bottom: 56, side: 32 };
    const availW = Math.max(40, width - 2 * pad.side);
    const availH = Math.max(40, height - pad.top - pad.bottom);
    const zoom = Math.min(availW / Math.max(box.w, 1), availH / Math.max(box.h, 1), 1.7);
    this.cy.viewport({
      zoom,
      pan: {
        x: pad.side + (availW - box.w * zoom) / 2 - box.x1 * zoom,
        y: pad.top + (availH - box.h * zoom) / 2 - box.y1 * zoom,
      },
    });
  }

  // ---------------------------------------------------------------- state

  setTool(tool) {
    this.cancelLink();
    this.closeEditor();
    this.tool = tool;
    this.wrap.dataset.mode = tool;
    this.cy.autoungrabify(tool !== 'move');
    this.cy.userPanningEnabled(tool !== 'edge');
    if (tool !== 'move') this.select(null);
    this.applyState();
  }

  setState(state, source) {
    this.state = state;
    this.source = source;
    this.applyState();
    this.renderActions();
  }

  setPath(vertices, edges) {
    this.pathVertices = vertices;
    this.pathEdges = edges;
    this.applyState();
  }

  applyState() {
    const s = this.state;
    const { edges, directed } = this.model;
    const n = this.model.n;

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
    const deleting = this.tool === 'delete';

    this.cy.batch(() => {
      for (let i = 0; i < n; i++) {
        const classes = ['vertex'];
        if (i === this.source) classes.push('source');
        if (s) {
          if (i === s.current) classes.push('current');
          else if (s.extracted[i]) classes.push('settled');
          else if (s.queue.has(i)) classes.push('queued');
          if (s.finished && s.dist[i] === null) classes.push('unreachable');
          if (s.frontier?.has(i)) classes.push('frontier');
          if (s.pivots?.has(i)) classes.push('pivot');
        }
        if (this.pathVertices.has(i)) classes.push('on-path');
        if (this.hover === i) classes.push(deleting ? 'hover-delete' : 'hover');
        if (this.selected?.kind === 'vertex' && this.selected.index === i) classes.push('picked');
        if (this.link?.target === i) classes.push('link-target');
        this.cy.getElementById(`n${i}`).classes(classes.join(' '));

        const badge = this.cy.getElementById(`d${i}`);
        const badgeClasses = ['badge'];
        if (!s) badgeClasses.push('empty');
        else if (i === s.distChanged) badgeClasses.push('changed');
        else if (s.extracted[i]) badgeClasses.push('final');
        const text = s ? formatNumber(s.dist[i]) : '';
        badge.data({ label: text, w: 10 + 7 * text.length });
        badge.classes(badgeClasses.join(' '));
      }

      edges.forEach((edge, i) => {
        const classes = [];
        if (directed) classes.push('directed');
        if (treeEdges.has(i)) classes.push('tree');
        if (this.pathEdges.has(i)) classes.push('on-path');
        if (i === activeEdge) {
          classes.push(s.edge.status);
          if (!directed) classes.push(edge.from === s.edge.from ? 'arrow-fwd' : 'arrow-back');
        }
        if (this.selected?.kind === 'edge' && this.selected.index === i) classes.push('picked');
        if (deleting && this.hoverEdge === i) classes.push('hover-delete');
        this.cy.getElementById(`e${i}`).classes(classes.join(' '));
      });
    });
  }

  // ---------------------------------------------------------------- events

  bindCyEvents() {
    const cy = this.cy;

    cy.on('tap', 'node.vertex', (e) => this.onTapVertex(e.target.data('v'), e.position));
    cy.on('tap', 'edge', (e) => {
      const index = e.target.data('e');
      if (index !== undefined) this.onTapEdge(index);
    });
    cy.on('tap', (e) => {
      if (e.target === cy) this.onTapBackground(e.position);
    });
    cy.on('dbltap', 'node.vertex', (e) => {
      if (this.tool === 'move') this.hooks.onSetSource(e.target.data('v'));
    });
    cy.on('dbltap', 'edge', (e) => {
      const index = e.target.data('e');
      if (this.tool === 'move' && index !== undefined) this.editWeight(index);
    });

    cy.on('mouseover', 'node.vertex', (e) => this.setHover(e.target.data('v')));
    cy.on('mouseout', 'node.vertex', () => this.setHover(null));
    cy.on('mouseover', 'edge', (e) => {
      this.hoverEdge = e.target.data('e') ?? null;
      if (this.tool === 'delete') this.applyState();
    });
    cy.on('mouseout', 'edge', () => {
      this.hoverEdge = null;
      if (this.tool === 'delete') this.applyState();
    });

    cy.on('position', 'node.vertex', (e) => {
      const node = e.target;
      const v = node.data('v');
      const p = node.position();
      cy.getElementById(`d${v}`).position({ x: p.x, y: p.y + this.r + 14 });
      if (!this.syncing && this.model.vertices[v]) {
        this.model.vertices[v].x = p.x / SCALE;
        this.model.vertices[v].y = p.y / SCALE;
      }
      if (this.selected?.kind === 'vertex' && this.selected.index === v) this.positionActions();
    });
    cy.on('viewport', () => {
      this.positionActions();
      this.positionEditor();
    });

    // Link tool: press on a vertex and drag to another, or click one vertex and then another.
    cy.on('tapstart', 'node.vertex', (e) => {
      if (this.tool === 'edge' && !this.link) this.startLink(e.target.data('v'), e.position);
    });
    cy.on('tapdrag mousemove', (e) => {
      if (!this.link) return;
      cy.getElementById('ghost').position(e.position);
      const from = toCy(this.model.vertices[this.link.from]);
      if (Math.hypot(e.position.x - from.x, e.position.y - from.y) > this.r) this.link.moved = true;
      const target = this.vertexAt(e.position);
      const next = target !== this.link.from ? target : null;
      if (next !== this.link.target) {
        this.link.target = next;
        this.applyState();
      }
    });
    // Right mouse button aborts a link in progress. A native listener, because Cytoscape
    // does not report a right press while the left button is held mid-drag.
    cy.container().addEventListener('mousedown', (e) => {
      if (e.button === 2 && this.link) {
        e.preventDefault();
        e.stopPropagation();
        this.cancelLink();
      }
    }, true);
    cy.container().addEventListener('contextmenu', (e) => e.preventDefault());

    // Dragging vertices is one undo step per drag (saved only if something moved).
    cy.on('grab', 'node.vertex', () => {
      this.dragStart = this.model.snapshot();
    });
    cy.on('free', 'node.vertex', () => {
      const before = this.dragStart;
      this.dragStart = null;
      if (before && before.vertices.some((p, i) => p.x !== this.model.vertices[i]?.x || p.y !== this.model.vertices[i]?.y)) {
        this.model.pushHistory(before);
      }
    });

    cy.on('tapend', (e) => {
      if (!this.link) return;
      if (this.link.moved && !this.link.pending) this.finishLink(this.vertexAt(e.position), e.position);
      else this.link.pending = true;
    });
  }

  vertexAt(pos) {
    let hit = null;
    this.model.vertices.forEach((p, i) => {
      const c = toCy(p);
      if (Math.hypot(c.x - pos.x, c.y - pos.y) <= this.r + 4) hit = i;
    });
    return hit;
  }

  setHover(v) {
    if (this.hover === v) return;
    this.hover = v;
    this.applyState();
    this.hooks.onHover(v);
  }

  onTapVertex(v, position) {
    switch (this.tool) {
      case 'move': {
        const same = this.selected?.kind === 'vertex' && this.selected.index === v;
        this.select(same ? null : { kind: 'vertex', index: v });
        break;
      }
      case 'edge':
        if (this.link?.pending && v !== this.link.from) this.finishLink(v, position);
        break;
      case 'delete':
        this.hover = null;
        this.model.removeVertex(v);
        break;
      default:
        break;
    }
  }

  onTapEdge(index) {
    if (this.tool === 'move') {
      const same = this.selected?.kind === 'edge' && this.selected.index === index;
      this.select(same ? null : { kind: 'edge', index });
    } else if (this.tool === 'delete') {
      this.model.removeEdge(index);
    }
  }

  onTapBackground(position) {
    if (this.tool === 'move') this.select(null);
    else if (this.tool === 'vertex') this.model.addVertex(position.x / SCALE, position.y / SCALE);
    else if (this.tool === 'edge' && this.link?.pending) this.finishLink(null, position);
  }

  // ------------------------------------------------------------------ link

  startLink(from, position, pending = false) {
    this.cancelLink();
    this.link = { from, moved: false, pending, target: null };
    this.cy.add([
      { group: 'nodes', data: { id: 'ghost' }, position: { x: position.x, y: position.y }, classes: 'ghost' },
      { group: 'edges', data: { id: 'ghost-edge', source: `n${from}`, target: 'ghost' }, classes: 'ghost-edge' },
    ]);
  }

  cancelLink() {
    if (!this.link) return;
    this.link = null;
    this.cy.remove('#ghost, #ghost-edge');
    this.applyState();
  }

  finishLink(target, position) {
    const from = this.link.from;
    this.cancelLink();
    let index = -1;
    if (target !== null && target !== from) {
      index = this.model.addEdge(from, target, this.lastWeight);
    } else if (target === null && position) {
      const origin = toCy(this.model.vertices[from]);
      if (Math.hypot(position.x - origin.x, position.y - origin.y) > this.r * 3) {
        index = this.model.batch(() => {
          const created = this.model.addVertex(position.x / SCALE, position.y / SCALE);
          return this.model.addEdge(from, created, this.lastWeight);
        });
      }
    }
    if (index >= 0) this.editWeight(index);
  }

  // ------------------------------------------------------------- selection

  select(selection) {
    this.selected = selection;
    this.applyState();
    this.renderActions();
  }

  deleteSelected() {
    const sel = this.selected;
    if (!sel) return false;
    this.selected = null;
    if (sel.kind === 'vertex') this.model.removeVertex(sel.index);
    else this.model.removeEdge(sel.index);
    return true;
  }

  renderActions() {
    const sel = this.selected;
    if (!sel || this.tool !== 'move') {
      this.actions.hidden = true;
      return;
    }
    const button = (action, iconName, title, disabled = false) =>
      `<button type="button" data-action="${action}" title="${title}" aria-label="${title}"${disabled ? ' disabled' : ''}>${icon(iconName)}</button>`;

    if (sel.kind === 'vertex') {
      const isSource = sel.index === this.source;
      this.actions.innerHTML =
        `<span class="ea-title">v${sel.index}</span>` +
        button('source', 'flag', isSource ? 'Already the source' : 'Set as source', isSource) +
        button('link', 'link', 'Connect to another vertex') +
        button('delete', 'trash', 'Delete vertex');
    } else {
      const edge = this.model.edges[sel.index];
      const arrow = this.model.directed ? '→' : '–';
      this.actions.innerHTML =
        `<span class="ea-title">${edge.from} ${arrow} ${edge.to}</span>` +
        button('weight', 'pencil', 'Edit weight') +
        button('delete', 'trash', 'Delete edge');
    }
    this.actions.hidden = false;
    this.actions.onclick = (event) => {
      const action = event.target.closest('button')?.dataset.action;
      if (!action) return;
      if (action === 'source') {
        this.hooks.onSetSource(sel.index);
      } else if (action === 'link') {
        const v = sel.index;
        this.hooks.requestTool('edge');
        this.startLink(v, toCy(this.model.vertices[v]), true);
      } else if (action === 'delete') {
        this.deleteSelected();
      } else if (action === 'weight') {
        this.editWeight(sel.index);
      }
    };
    this.positionActions();
  }

  positionActions() {
    const sel = this.selected;
    if (!sel || this.actions.hidden) return;
    let p;
    let offset;
    if (sel.kind === 'vertex') {
      const node = this.cy.getElementById(`n${sel.index}`);
      if (node.empty()) return;
      p = node.renderedPosition();
      offset = this.r * this.cy.zoom() + 12;
    } else {
      const edge = this.cy.getElementById(`e${sel.index}`);
      if (edge.empty()) return;
      p = edge.renderedMidpoint();
      offset = 16;
    }
    this.actions.style.left = `${p.x}px`;
    this.actions.style.top = `${p.y - offset}px`;
  }

  // ---------------------------------------------------------- weight editor

  bindEditor() {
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
  }

  editWeight(index) {
    if (!this.model.edges[index]) return;
    this.editing = index;
    this.editor.value = formatNumber(this.model.edges[index].weight);
    this.editor.hidden = false;
    this.positionEditor();
    this.editor.focus();
    this.editor.select();
  }

  positionEditor() {
    if (this.editing === null) return;
    const edge = this.cy.getElementById(`e${this.editing}`);
    if (edge.empty()) return;
    const p = edge.renderedMidpoint();
    this.editor.style.left = `${p.x}px`;
    this.editor.style.top = `${p.y}px`;
  }

  commitWeight() {
    if (this.editing === null) return;
    const text = this.editor.value.trim().replace(',', '.');
    const weight = Number(text);
    const index = this.editing;
    this.closeEditor();
    if (!text || !Number.isFinite(weight) || weight < 0) {
      this.hooks.onMessage?.('Weight must be a non-negative number.');
      return;
    }
    this.lastWeight = weight;
    if (this.model.edges[index] && this.model.edges[index].weight !== weight) {
      this.model.setWeight(index, weight);
    }
  }

  closeEditor() {
    if (this.editing === null) return;
    this.editing = null;
    this.editor.hidden = true;
  }
}
