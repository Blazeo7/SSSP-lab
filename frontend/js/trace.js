// Replays the step trace returned by POST /api/simulations.
// The state after k steps is the result of applying events 0..k-1 to the initial state.

export function formatNumber(value) {
  if (value === null || value === undefined) return '∞';
  if (Number.isInteger(value)) return String(value);
  return String(Number(value.toFixed(2)));
}

function initialState(n) {
  return {
    dist: new Array(n).fill(null),
    pred: new Array(n).fill(null),
    extracted: new Uint8Array(n),
    queue: new Map(),
    current: -1,
    edge: null,
    finished: false,
    order: [],
    queueChange: null,
    distChanged: -1,
  };
}

export class Tracer {
  constructor(n, steps) {
    this.n = n;
    this.steps = steps;
    this.reset();
  }

  reset() {
    this.position = 0;
    this.state = initialState(this.n);
  }

  /** State after applying the first k steps. Moving forward is incremental. */
  at(k) {
    if (k < this.position) this.reset();
    while (this.position < k) this.apply(this.steps[this.position++]);
    return this.state;
  }

  apply(step) {
    const s = this.state;
    const v = step.vertex;
    const o = step.otherVertex;
    s.queueChange = null;
    s.distChanged = -1;

    switch (step.action) {
      case 'source_initialized':
        s.dist[v] = 0;
        s.queue.set(v, 0);
        s.queueChange = { vertex: v, kind: 'insert' };
        s.distChanged = v;
        break;
      case 'vertex_extracted':
        s.queue.delete(v);
        s.extracted[v] = 1;
        s.current = v;
        s.edge = null;
        s.order.push(v);
        break;
      case 'edge_examined':
        s.edge = { from: v, to: o, weight: step.edgeWeight, status: 'examined' };
        break;
      case 'edge_relaxed': {
        const kind = s.queue.has(o) ? 'decrease' : 'insert';
        s.dist[o] = step.newDistance;
        s.pred[o] = v;
        s.queue.set(o, step.newDistance);
        s.queueChange = { vertex: o, kind };
        s.distChanged = o;
        s.edge = { from: v, to: o, weight: step.edgeWeight, status: 'relaxed' };
        break;
      }
      case 'edge_not_relaxed':
        s.edge = { from: v, to: o, weight: step.edgeWeight, status: 'rejected' };
        break;
      case 'vertex_settled':
        s.current = -1;
        s.edge = null;
        break;
      case 'algorithm_finished':
        s.finished = true;
        s.current = -1;
        s.edge = null;
        break;
      default:
        break;
    }
  }
}

/** Plain-language description of a step, given the state right after it was applied. */
export function describe(step, state) {
  const f = formatNumber;
  const v = step.vertex;
  const o = step.otherVertex;
  switch (step.action) {
    case 'source_initialized':
      return `Start at vertex ${v}: set d(${v}) = 0 and insert it into the priority queue.`;
    case 'vertex_extracted':
      return `Extract-min returns vertex ${v} with d = ${f(step.newDistance)}. This distance is now final.`;
    case 'edge_examined':
      return `Examine edge ${v} → ${o} with weight ${f(step.edgeWeight)}.`;
    case 'edge_relaxed': {
      const sum = `${f(state.dist[v])} +${f(step.edgeWeight)} = ${f(step.newDistance)}`;
      const action =
        step.oldDistance === null
          ? `insert ${o} into the queue`
          : `decrease the key of ${o}`;
      return `Relax ${v} → ${o}: ${sum} < ${f(step.oldDistance)}. Set d(${o}) = ${f(step.newDistance)}, predecessor ${v}, and ${action}.`;
    }
    case 'edge_not_relaxed': {
      if (state.extracted[o]) {
        return `Vertex ${o} is already settled, so edge ${v} → ${o} can't improve it.`;
      }
      const candidate = (state.dist[v] ?? 0) + step.edgeWeight;
      return `No improvement: ${f(state.dist[v])} + ${f(step.edgeWeight)} = ${f(candidate)} ≥ ${f(step.oldDistance)}. d(${o}) stays.`;
    }
    case 'vertex_settled':
      return `All outgoing edges of ${v} are examined. Vertex ${v} is done.`;
    case 'algorithm_finished': {
      const reached = state.dist.filter((d) => d !== null).length;
      const unreachable = state.dist.length - reached;
      return unreachable === 0
        ? `The queue is empty. Finished: all ${reached} vertices are reachable.`
        : `The queue is empty. Finished: ${reached} vertices reached, ${unreachable} unreachable.`;
    }
    default:
      return step.action;
  }
}
