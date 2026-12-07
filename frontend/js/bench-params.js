// Benchmark parameter files: every setting of the Benchmark form as JSON, so a run can be saved,
// shared and repeated. A results JSON export embeds the same object under `parameters`, so it can
// be imported too.

export const PARAMETERS_FORMAT = 'sssp-benchmark-parameters';
export const PARAMETERS_VERSION = 1;

// Bounds of the form controls (index.html); an imported value outside them is rejected.
const STEPS = { min: 1, max: 20 };
const WEIGHT = { min: 1, max: 100 };
const REPETITIONS = { min: 1, max: 10 };
const NAME_MAX_LENGTH = 80;

const SPACINGS = ['log', 'linear'];
const SWEEPS = ['size', 'density'];
const TIMINGS = ['sequential', 'parallel'];
const STATISTICS = ['median', 'mean', 'min'];
const MEASURES = ['time', 'perEdge', 'normalized'];

/** File-name-safe version of a benchmark name; empty names fall back to "benchmark". */
export function fileStem(name) {
  const stem = String(name ?? '').trim().replace(/[^\w.-]+/g, '-').replace(/^[-.]+|[-.]+$/g, '');
  return stem || 'benchmark';
}

/**
 * Parses the text of a parameter file (or of a results JSON export) into a parameters object.
 * Missing fields stay undefined, so the form keeps its current value for them. Throws an Error whose
 * message lists every problem.
 */
export function parseParameters(text) {
  let data;
  try {
    data = JSON.parse(text);
  } catch {
    throw new Error('The file is not valid JSON.');
  }
  // A results export carries its parameters in a field.
  if (data && typeof data === 'object' && data.format !== PARAMETERS_FORMAT && data.parameters) {
    data = data.parameters;
  }
  if (!data || typeof data !== 'object' || Array.isArray(data) || data.format !== PARAMETERS_FORMAT) {
    throw new Error('Not a benchmark parameter file (format "sssp-benchmark-parameters" expected).');
  }
  if (data.version !== PARAMETERS_VERSION) {
    throw new Error(`Unsupported parameter file version ${JSON.stringify(data.version)}; expected ${PARAMETERS_VERSION}.`);
  }

  const errors = [];
  const check = (value, path, valid, expected) => {
    if (value === undefined) return undefined;
    if (valid(value)) return value;
    errors.push(`${path} must be ${expected}.`);
    return undefined;
  };
  const integer = (min, max = Infinity) => (v) => Number.isInteger(v) && v >= min && v <= max;
  const number = (min) => (v) => typeof v === 'number' && Number.isFinite(v) && v >= min;
  const bool = (v) => typeof v === 'boolean';
  const oneOf = (values) => (v) => values.includes(v);
  const ids = (v) => Array.isArray(v) && v.every((id) => typeof id === 'string' && id.length > 0);
  const section = (value, path) => {
    if (value === undefined) return {};
    if (value && typeof value === 'object' && !Array.isArray(value)) return value;
    errors.push(`${path} must be an object.`);
    return {};
  };

  const size = section(data.size, 'size');
  const density = section(data.density, 'density');
  const graph = section(data.graph, 'graph');
  const chart = section(data.chart, 'chart');

  const result = {
    name: check(data.name, 'name', (v) => typeof v === 'string' && v.length <= NAME_MAX_LENGTH, `a string of at most ${NAME_MAX_LENGTH} characters`),
    sweep: check(data.sweep, 'sweep', oneOf(SWEEPS), `one of ${SWEEPS.join(', ')}`),
    size: {
      from: check(size.from, 'size.from', integer(1), 'a positive integer'),
      to: check(size.to, 'size.to', integer(1), 'a positive integer'),
      steps: check(size.steps, 'size.steps', integer(STEPS.min, STEPS.max), `an integer from ${STEPS.min} to ${STEPS.max}`),
      spacing: check(size.spacing, 'size.spacing', oneOf(SPACINGS), `one of ${SPACINGS.join(', ')}`),
      averageDegree: check(size.averageDegree, 'size.averageDegree', number(0), 'a non-negative number'),
    },
    density: {
      vertexCount: check(density.vertexCount, 'density.vertexCount', integer(1), 'a positive integer'),
      from: check(density.from, 'density.from', number(0), 'a non-negative number'),
      to: check(density.to, 'density.to', number(0), 'a non-negative number'),
      steps: check(density.steps, 'density.steps', integer(STEPS.min, STEPS.max), `an integer from ${STEPS.min} to ${STEPS.max}`),
    },
    graph: {
      type: check(graph.type, 'graph.type', (v) => typeof v === 'string' && v.length > 0, 'a generator id'),
      integerWeights: check(graph.integerWeights, 'graph.integerWeights', bool, 'true or false'),
      directed: check(graph.directed, 'graph.directed', bool, 'true or false'),
      connected: check(graph.connected, 'graph.connected', bool, 'true or false'),
      minWeight: check(graph.minWeight, 'graph.minWeight', integer(WEIGHT.min, WEIGHT.max), `an integer from ${WEIGHT.min} to ${WEIGHT.max}`),
      maxWeight: check(graph.maxWeight, 'graph.maxWeight', integer(WEIGHT.min, WEIGHT.max), `an integer from ${WEIGHT.min} to ${WEIGHT.max}`),
      seed: check(graph.seed, 'graph.seed', integer(0), 'a non-negative integer'),
    },
    algorithms: check(data.algorithms, 'algorithms', ids, 'a list of algorithm ids'),
    queues: check(data.queues, 'queues', ids, 'a list of queue ids'),
    repetitions: check(data.repetitions, 'repetitions', integer(REPETITIONS.min, REPETITIONS.max), `an integer from ${REPETITIONS.min} to ${REPETITIONS.max}`),
    timing: check(data.timing, 'timing', oneOf(TIMINGS), `one of ${TIMINGS.join(', ')}`),
    chart: {
      statistic: check(chart.statistic, 'chart.statistic', oneOf(STATISTICS), `one of ${STATISTICS.join(', ')}`),
      measure: check(chart.measure, 'chart.measure', oneOf(MEASURES), `one of ${MEASURES.join(', ')}`),
      xLog: check(chart.xLog, 'chart.xLog', bool, 'true or false'),
      yLog: check(chart.yLog, 'chart.yLog', bool, 'true or false'),
    },
  };

  const { minWeight, maxWeight } = result.graph;
  if (minWeight !== undefined && maxWeight !== undefined && minWeight > maxWeight) {
    errors.push('graph.minWeight must not exceed graph.maxWeight.');
  }
  if (errors.length) throw new Error(errors.join(' '));
  return result;
}
