// Editable graph shown in the visualizer: vertices with positions plus weighted edges.
// Fires a `change` event whose detail.kind is
//   'structure' – vertices, edges, weights or direction changed (the trace is stale), or
//   'position'  – only vertex positions changed (redraw only).
// detail.fit is true when the whole graph was replaced and the view should zoom to fit it.

export class GraphModel extends EventTarget {
  constructor() {
    super();
    this.vertices = [];
    this.edges = [];
    this.directed = true;
  }

  get n() {
    return this.vertices.length;
  }

  emit(kind, fit = false) {
    this.dispatchEvent(new CustomEvent('change', { detail: { kind, fit } }));
  }

  load({ directed, edges }, positions) {
    this.vertices = positions.map(({ x, y }) => ({ x, y }));
    this.edges = edges.map(({ from, to, weight }) => ({ from, to, weight }));
    this.directed = directed;
    this.emit('structure', true);
  }

  clear() {
    this.vertices = [];
    this.edges = [];
    this.emit('structure', true);
  }

  setPositions(positions) {
    positions.forEach((p, i) => {
      this.vertices[i].x = p.x;
      this.vertices[i].y = p.y;
    });
    this.emit('position', true);
  }

  addVertex(x, y) {
    this.vertices.push({ x, y });
    this.emit('structure');
    return this.n - 1;
  }

  removeVertex(index) {
    this.vertices.splice(index, 1);
    const shift = (v) => (v > index ? v - 1 : v);
    this.edges = this.edges
      .filter((e) => e.from !== index && e.to !== index)
      .map((e) => ({ from: shift(e.from), to: shift(e.to), weight: e.weight }));
    this.emit('structure');
  }

  moveVertex(index, x, y) {
    this.vertices[index].x = x;
    this.vertices[index].y = y;
    this.emit('position');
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
    this.edges.splice(index, 1);
    this.emit('structure');
  }

  setWeight(index, weight) {
    this.edges[index].weight = weight;
    this.emit('structure');
  }

  /** Switching to undirected merges u→v and v→u into one edge with the smaller weight. */
  setDirected(directed) {
    if (directed === this.directed) return;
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
