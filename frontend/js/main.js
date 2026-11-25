import { api, apiBase, setApiBase } from './api.js';
import { Benchmark } from './benchmark.js';
import { hydrateIcons, icon } from './icons.js';
import { initSliders } from './sliders.js';
import { Visualizer } from './visualizer.js';

hydrateIcons();
initSliders();

const views = {
  visualize: { root: document.getElementById('view-visualize') },
  benchmark: { root: document.getElementById('view-benchmark') },
};
views.visualize.controller = new Visualizer(views.visualize.root);
views.benchmark.controller = new Benchmark(views.benchmark.root);

// `?debug` exposes the controllers for console inspection and automated UI checks.
if (new URLSearchParams(location.search).has('debug')) window.sp = views;

function route() {
  const name = location.hash.replace(/^#\/?/, '') || 'visualize';
  const current = views[name] ? name : 'visualize';
  for (const [key, view] of Object.entries(views)) {
    const active = key === current;
    view.root.hidden = !active;
    view.controller.setActive(active);
  }
  for (const sub of document.querySelectorAll('.topbar-sub [data-for]')) {
    sub.hidden = sub.dataset.for !== current;
  }
  for (const link of document.querySelectorAll('.view-tabs a')) {
    const active = link.dataset.view === current;
    link.classList.toggle('is-active', active);
    if (active) link.setAttribute('aria-current', 'page');
    else link.removeAttribute('aria-current');
  }
  // Cytoscape measures its container; it was hidden while another view was shown.
  if (current === 'visualize') views.visualize.controller.canvas.cy.resize();
}
window.addEventListener('hashchange', route);
route();

// -------------------------------------------------------------------- theme

const themeButton = document.getElementById('theme-toggle');

function renderThemeButton() {
  const dark = document.documentElement.dataset.theme !== 'light';
  themeButton.innerHTML = icon(dark ? 'sun' : 'moon');
  themeButton.title = dark ? 'Light theme' : 'Dark theme';
  themeButton.setAttribute('aria-label', themeButton.title);
}

themeButton.addEventListener('click', () => {
  const next = document.documentElement.dataset.theme === 'light' ? 'dark' : 'light';
  document.documentElement.dataset.theme = next;
  localStorage.setItem('sp.theme', next);
  renderThemeButton();
  views.visualize.controller.canvas.refreshTheme();
  views.benchmark.controller.renderChart();
});
renderThemeButton();

// ------------------------------------------------------------ backend status

const status = document.getElementById('backend');
const statusText = status.querySelector('.backend-text');
const urlInput = document.getElementById('backend-url');
const help = document.getElementById('backend-help');

function setStatus(state, text) {
  status.dataset.state = state;
  statusText.textContent = text;
}

async function connect() {
  setStatus('pending', 'Connecting');
  urlInput.value = apiBase();
  let catalog;
  let generators;
  try {
    [catalog, generators] = await Promise.all([api.catalog(), api.generators()]);
  } catch (error) {
    setStatus('down', 'Offline');
    help.textContent = `${error.message} Start ./build/backend/shortest_path_backend, or change the address.`;
    return;
  }
  setStatus('ok', 'Online');
  help.textContent = `Connected to ${apiBase()}`;
  // Outside the try: a UI bug here should surface in the console, not as "Offline".
  for (const view of Object.values(views)) view.controller.setCatalog(catalog, generators);
}

document.getElementById('backend-form').addEventListener('submit', (event) => {
  event.preventDefault();
  setApiBase(urlInput.value);
  status.querySelector('details').open = false;
  connect();
});

connect();
