// Editable graph shown in the visualizer: vertices with positions plus weighted edges.
// Fires a `change` event whose detail is { kind, fit, restored }:
//   kind 'structure' – vertices, edges, weights or direction changed (the trace is stale),
//   kind 'position'  – only vertex positions changed (redraw only),
//   fit              – the whole graph was replaced; the view should zoom to fit it,
//   restored         – set by undo/redo: the `extra` state saved with the snapshot.
// Every edit saves a snapshot first, so it can be undone (and redone).

const HISTORY_LIMIT = 100;

export class GraphModel extends EventTarget {
  constructor() {
    super();
    this.vertices = [];
    this.edges = [];
    this.directed = true;
    this.undoStack = [];
    this.redoStack = [];
    this.batchDepth = 0;
    /** Extra state stored with each snapshot (the visualizer stores its source vertex). */
    this.snapshotExtra = () => null;
  }

  get n() {
    return this.vertices.length;
  }

  emit(kind, fit = false, restored = null) {
    this.dispatchEvent(new CustomEvent('change', { detail: { kind, fit, restored } }));
  }

  // ---------------------------------------------------------------- history

  snapshot() {
    return {
      vertices: this.vertices.map(({ x, y }) => ({ x, y })),
      edges: this.edges.map(({ from, to, weight }) => ({ from, to, weight })),
      directed: this.directed,
      extra: this.snapshotExtra(),
    };
  }

  /** Saves the current state (or a state captured earlier) as an undo step. */
  pushHistory(snapshot = this.snapshot()) {
    this.undoStack.push(snapshot);
    if (this.undoStack.length > HISTORY_LIMIT) this.undoStack.shift();
    this.redoStack = [];
    this.dispatchEvent(new CustomEvent('history'));
  }

  checkpoint() {
    if (this.batchDepth === 0) this.pushHistory();
  }

  /** Runs several edits as one undo step. */
  batch(fn) {
    this.checkpoint();
    this.batchDepth++;
    try {
      return fn();
    } finally {
      this.batchDepth--;
    }
  }

  resetHistory() {
    this.undoStack = [];
    this.redoStack = [];
    this.dispatchEvent(new CustomEvent('history'));
  }

  get canUndo() {
    return this.undoStack.length > 0;
  }

  get canRedo() {
    return this.redoStack.length > 0;
  }

  undo() {
    if (!this.canUndo) return;
    this.redoStack.push(this.snapshot());
    this.restore(this.undoStack.pop());
  }

  redo() {
    if (!this.canRedo) return;
    this.undoStack.push(this.snapshot());
    this.restore(this.redoStack.pop());
  }

  restore(snapshot) {
    // Coming back from an empty canvas (e.g. undoing Clear), the view has nothing to keep.
    const fit = this.n === 0;
    this.vertices = snapshot.vertices.map(({ x, y }) => ({ x, y }));
    this.edges = snapshot.edges.map(({ from, to, weight }) => ({ from, to, weight }));
    this.directed = snapshot.directed;
    this.dispatchEvent(new CustomEvent('history'));
    this.emit('structure', fit, snapshot.extra ?? {});
  }

  // ---------------------------------------------------------------- edits

  load({ directed, edges }, positions) {
    this.checkpoint();
    this.vertices = positions.map(({ x, y }) => ({ x, y }));
    this.edges = edges.map(({ from, to, weight }) => ({ from, to, weight }));
    this.directed = directed;
    this.emit('structure', true);
  }

  clear() {
    if (this.n === 0) return;
    this.checkpoint();
    this.vertices = [];
    this.edges = [];
    this.emit('structure', true);
  }

  setPositions(positions) {
    this.checkpoint();
    positions.forEach((p, i) => {
      this.vertices[i].x = p.x;
      this.vertices[i].y = p.y;
    });
    this.emit('position', true);
  }

  addVertex(x, y) {
    this.checkpoint();
    this.vertices.push({ x, y });
    this.emit('structure');
    return this.n - 1;
  }

  removeVertex(index) {
    this.checkpoint();
    this.vertices.splice(index, 1);
    const shift = (v) => (v > index ? v - 1 : v);
    this.edges = this.edges
      .filter((e) => e.from !== index && e.to !== index)
      .map((e) => ({ from: shift(e.from), to: shift(e.to), weight: e.weight }));
    this.emit('structure');
  }

  connects(edge, from, to) {
    return (
      (edge.from === from && edge.to === to) ||
      (!this.directed && edge.from === to && edge.to === from)
    );
  }

  /** Index of an edge from → to (either orientation when undirected); -1 if none. */
  findEdge(from, to, weightHint) {
    let best = -1;
    let bestDiff = Infinity;
    this.edges.forEach((edge, i) => {
      if (!this.connects(edge, from, to)) return;
      const diff = weightHint === undefined ? 0 : Math.abs(edge.weight - weightHint);
      if (diff < bestDiff) {
        best = i;
        bestDiff = diff;
      }
    });
    return best;
  }

  /** Adds an edge, or updates the weight if the two vertices are already connected. */
  addEdge(from, to, weight) {
    if (from === to) return -1;
    this.checkpoint();
    let index = this.findEdge(from, to);
    if (index >= 0) {
      this.edges[index].weight = weight;
    } else {
      this.edges.push({ from, to, weight });
      index = this.edges.length - 1;
    }
    this.emit('structure');
    return index;
  }

  removeEdge(index) {
    this.checkpoint();
    this.edges.splice(index, 1);
    this.emit('structure');
  }

  setWeight(index, weight) {
    this.checkpoint();
    this.edges[index].weight = weight;
    this.emit('structure');
  }

  /** Switching to undirected merges u→v and v→u into one edge with the smaller weight. */
  setDirected(directed) {
    if (directed === this.directed) return;
    this.checkpoint();
    if (!directed) {
      const byPair = new Map();
      for (const edge of this.edges) {
        const key = `${Math.min(edge.from, edge.to)}-${Math.max(edge.from, edge.to)}`;
        const kept = byPair.get(key);
        if (!kept || edge.weight < kept.weight) byPair.set(key, { ...edge });
      }
      this.edges = [...byPair.values()];
    }
    this.directed = directed;
    this.emit('structure');
  }

  toApi() {
    return {
      vertexCount: this.n,
      directed: this.directed,
      edges: this.edges.map(({ from, to, weight }) => ({ from, to, weight })),
    };
  }
}
