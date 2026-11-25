import { api, apiBase, setApiBase } from './api.js';
import { Benchmark } from './benchmark.js';
import { Visualizer } from './visualizer.js';

const views = {
  visualize: { root: document.getElementById('view-visualize') },
  benchmark: { root: document.getElementById('view-benchmark') },
};
views.visualize.controller = new Visualizer(views.visualize.root);
views.benchmark.controller = new Benchmark(views.benchmark.root);

function route() {
  const name = location.hash.replace(/^#\/?/, '') || 'visualize';
  const current = views[name] ? name : 'visualize';
  for (const [key, view] of Object.entries(views)) {
    const active = key === current;
    view.root.hidden = !active;
    view.controller.setActive(active);
  }
  for (const tab of document.querySelectorAll('.tabs a')) {
    const active = tab.dataset.view === current;
    tab.classList.toggle('is-active', active);
    if (active) tab.setAttribute('aria-current', 'page');
    else tab.removeAttribute('aria-current');
  }
}
window.addEventListener('hashchange', route);
route();

// ------------------------------------------------------------ backend status

const status = document.getElementById('backend');
const statusText = status.querySelector('.backend-text');
const urlInput = document.getElementById('backend-url');

function setStatus(state, text) {
  status.dataset.state = state;
  statusText.textContent = text;
}

async function connect() {
  setStatus('pending', 'Connecting…');
  urlInput.value = apiBase();
  try {
    const [catalog, generators] = await Promise.all([api.catalog(), api.generators()]);
    for (const view of Object.values(views)) view.controller.setCatalog(catalog, generators);
    setStatus('ok', 'Backend connected');
    document.getElementById('backend-help').textContent = `Connected to ${apiBase()}.`;
  } catch (error) {
    setStatus('down', 'Backend offline');
    document.getElementById('backend-help').textContent =
      `${error.message} Start it with ./build/backend/shortest_path_backend --port 8080, or change the URL below.`;
  }
}

document.getElementById('backend-form').addEventListener('submit', (event) => {
  event.preventDefault();
  setApiBase(urlInput.value);
  status.querySelector('details').open = false;
  connect();
});

connect();
