// Replays the step trace of Duan et al. (BMSSP) returned by POST /api/simulations.
// The state has the same fields as trace.js (dist, pred, extracted, queue, current, edge, …), so the
// canvas and the distance table work unchanged, plus the recursion: a stack of call frames.
//
// A frame is one BMSSP call: its level, bound B, sources S, its own D (vertex → key), the pivots
// FindPivots kept, the reached set W, the batch it last pulled, and how many vertices it completed.
// Level 0 is the base case, a bounded Dijkstra whose heap is shown as its D.

import { formatNumber } from './trace.js';

function initialState(n) {
  return {
    dist: new Array(n).fill(null),
    pred: new Array(n).fill(null),
    extracted: new Uint8Array(n), // complete
    queue: new Map(), // D of the active call
    current: -1,
    edge: null,
    finished: false,
    queueChange: null,
    distChanged: -1,
    params: null,
    frames: [],
    frontier: new Set(), // sources of the active call
    pivots: new Set(), // pivots of the active call
    returned: null, // { level, bound, count } of the call that just finished
  };
}

function budget(params, level) {
  return level === 0 ? params.k + 1 : params.k * 2 ** (level * params.t);
}

export class DuanTracer {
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

  top() {
    const frames = this.state.frames;
    return frames[frames.length - 1] ?? null;
  }

  activate() {
    const s = this.state;
    const frame = this.top();
    s.queue = frame ? frame.queue : new Map();
    s.frontier = new Set(frame ? frame.sources : []);
    s.pivots = frame?.pivots ?? new Set();
  }

  apply(step) {
    const s = this.state;
    s.queueChange = null;
    s.distChanged = -1;
    s.returned = null;
    const frame = this.top();

    switch (step.action) {
      case 'algorithm_started':
        s.params = { k: step.k, t: step.t, levels: step.levels };
        break;
      case 'call_started': {
        if (s.frames.length === 0) s.dist[step.sources[0]] = 0;
        s.frames.push({
          level: step.level,
          bound: step.bound,
          sources: step.sources,
          queue: new Map(),
          pivots: null,
          reached: null,
          overflow: false,
          batch: null,
          batchBound: null,
          completed: 0,
          budget: s.params ? budget(s.params, step.level) : null,
        });
        s.current = -1;
        s.edge = null;
        this.activate();
        break;
      }
      case 'pivot_round':
        frame.round = step.round;
        frame.reached = new Set([...(frame.reached ?? frame.sources), ...step.vertices]);
        s.edge = null;
        break;
      case 'edge_relaxed':
        s.dist[step.otherVertex] = step.newDistance;
        s.pred[step.otherVertex] = step.vertex;
        s.distChanged = step.otherVertex;
        s.current = step.vertex;
        s.edge = { from: step.vertex, to: step.otherVertex, weight: step.edgeWeight, status: 'relaxed' };
        break;
      case 'pivots_chosen':
        frame.pivots = new Set(step.pivots);
        frame.reached = new Set(step.reached);
        frame.overflow = step.overflow;
        s.current = -1;
        s.edge = null;
        this.activate();
        break;
      case 'queue_inserted': {
        const kind = frame.queue.has(step.vertex) ? 'decrease' : 'insert';
        frame.queue.set(step.vertex, step.key);
        s.queueChange = { vertex: step.vertex, kind };
        break;
      }
      case 'queue_prepended':
        step.vertices.forEach((v, i) => frame.queue.set(v, step.keys[i]));
        s.queueChange = { vertices: new Set(step.vertices), kind: 'insert' };
        s.current = -1;
        s.edge = null;
        break;
      case 'queue_pulled':
        for (const v of step.batch) frame.queue.delete(v);
        frame.batch = step.batch;
        frame.batchBound = step.bound;
        s.current = -1;
        s.edge = null;
        break;
      case 'vertex_extracted':
        frame.queue.delete(step.vertex);
        s.extracted[step.vertex] = 1;
        frame.completed += 1;
        s.current = step.vertex;
        s.edge = null;
        break;
      case 'vertices_completed':
        for (const v of step.vertices) s.extracted[v] = 1;
        frame.completed += step.vertices.length;
        s.current = -1;
        s.edge = null;
        break;
      case 'call_finished': {
        s.frames.pop();
        const parent = this.top();
        // The base case counts its pops as it goes; a level-l call counts what its children return.
        if (parent) parent.completed += step.completed.length;
        s.returned = { level: step.level, bound: step.bound, count: step.completed.length, partial: step.bound !== frame.bound };
        s.current = -1;
        s.edge = null;
        this.activate();
        break;
      }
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

function list(vertices, limit = 8) {
  if (vertices.length === 0) return '∅';
  const shown = vertices.slice(0, limit).join(', ');
  return vertices.length > limit ? `{${shown}, … +${vertices.length - limit}}` : `{${shown}}`;
}

const bound = (value) => (value === null ? '∞' : formatNumber(value));
const where = (level) => (level === 0 ? 'base' : `L${level}`);

/**
 * Terse description of a step, given the state right after it was applied.
 * Returns { tag, kind, text } like trace.js.
 */
export function describeDuan(step, state) {
  const f = formatNumber;
  switch (step.action) {
    case 'algorithm_started':
      return { tag: 'Start', kind: 'source', text: `k = ${step.k}, t = ${step.t}: ${step.levels} levels, top call L${step.levels}` };
    case 'call_started':
      return step.level === 0
        ? { tag: 'Base', kind: 'current', text: `bounded Dijkstra from ${list(step.sources)} below ${bound(step.bound)}, at most ${state.params.k + 1} pops` }
        : { tag: 'Call', kind: 'current', text: `L${step.level}: S = ${list(step.sources)}, B = ${bound(step.bound)}` };
    case 'pivot_round':
      return { tag: 'Round', kind: 'relax', text: `${where(step.level)} Bellman-Ford round ${step.round}: ${step.vertices.length} reached below B` };
    case 'edge_relaxed':
      return {
        tag: 'Relax',
        kind: 'relax',
        text: `d(${step.otherVertex}): ${f(step.oldDistance)} → ${f(step.newDistance)} (${f(state.dist[step.vertex])} + ${f(step.edgeWeight)})`,
      };
    case 'pivots_chosen':
      return step.overflow
        ? { tag: 'Pivots', kind: 'source', text: `|W| = ${step.reached.length} > k·|S|: every source stays a pivot` }
        : { tag: 'Pivots', kind: 'source', text: `P = ${list(step.pivots)}: sources reaching ≥ k vertices of W (|W| = ${step.reached.length})` };
    case 'queue_inserted':
      return step.level === 0
        ? { tag: 'Push', kind: 'relax', text: `heap ← ${step.vertex} (key ${f(step.key)})` }
        : { tag: 'Insert', kind: 'relax', text: `D(L${step.level}) ← ${step.vertex} (key ${f(step.key)})` };
    case 'queue_prepended':
      return { tag: 'Prepend', kind: 'relax', text: `front of D(L${step.level}) ← ${list(step.vertices)}, all below B_i` };
    case 'queue_pulled':
      return { tag: 'Pull', kind: 'current', text: `D(L${step.level}) → batch ${list(step.batch)}, B_i = ${bound(step.bound)}` };
    case 'vertex_extracted':
      return { tag: 'Pop', kind: 'settled', text: `${step.vertex} with d = ${f(step.distance)}, now complete` };
    case 'vertices_completed':
      return { tag: 'Complete', kind: 'settled', text: `${list(step.vertices)} from W below B' (finished by Bellman-Ford)` };
    case 'call_finished': {
      const early = state.returned?.partial ? `, stopped early at B' = ${bound(step.bound)}` : '';
      return { tag: 'Return', kind: 'settled', text: `${where(step.level)} done: ${step.completed.length} completed${early}` };
    }
    case 'algorithm_finished': {
      const reached = state.dist.filter((d) => d !== null).length;
      const unreachable = state.dist.length - reached;
      return {
        tag: 'Done',
        kind: 'settled',
        text: unreachable === 0 ? `all ${reached} complete` : `${reached} complete, ${unreachable} unreachable`,
      };
    }
    default:
      return { tag: step.action, kind: 'muted', text: '' };
  }
}
