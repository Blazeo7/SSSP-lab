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

/**
 * Terse description of a step, given the state right after it was applied.
 * Returns { tag, kind, text }: a short action tag, its colour class, and one line of detail.
 */
export function describe(step, state) {
  const f = formatNumber;
  const v = step.vertex;
  const o = step.otherVertex;
  switch (step.action) {
    case 'source_initialized':
      return { tag: 'Init', kind: 'source', text: `d(${v}) = 0, push ${v}` };
    case 'vertex_extracted':
      return { tag: 'Extract', kind: 'current', text: `pop ${v} with d = ${f(step.newDistance)}, now final` };
    case 'edge_examined':
      return { tag: 'Examine', kind: 'current', text: `edge ${v} → ${o}, w = ${f(step.edgeWeight)}` };
    case 'edge_relaxed': {
      const op = step.oldDistance === null ? `push ${o}` : `decrease-key ${o}`;
      return {
        tag: 'Relax',
        kind: 'relax',
        text: `d(${o}): ${f(step.oldDistance)} → ${f(step.newDistance)} (${f(state.dist[v])} + ${f(step.edgeWeight)}), ${op}`,
      };
    }
    case 'edge_not_relaxed': {
      if (state.extracted[o]) {
        return { tag: 'Skip', kind: 'muted', text: `${o} already settled` };
      }
      const candidate = (state.dist[v] ?? 0) + step.edgeWeight;
      return {
        tag: 'Skip',
        kind: 'muted',
        text: `${f(state.dist[v])} + ${f(step.edgeWeight)} = ${f(candidate)} ≥ d(${o}) = ${f(step.oldDistance)}`,
      };
    }
    case 'vertex_settled':
      return { tag: 'Settle', kind: 'settled', text: `all edges of ${v} done` };
    case 'algorithm_finished': {
      const reached = state.dist.filter((d) => d !== null).length;
      const unreachable = state.dist.length - reached;
      return {
        tag: 'Done',
        kind: 'settled',
        text: unreachable === 0
          ? `queue empty, all ${reached} reached`
          : `queue empty, ${reached} reached, ${unreachable} unreachable`,
      };
    }
    default:
      return { tag: step.action, kind: 'muted', text: '' };
  }
}
