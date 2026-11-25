// Range sliders.
// - <input type="range" data-out="id">: shows its value in the <output> with that id.
// - .range2 with two range inputs: a min–max pair on one track. The handles can't cross,
//   and the output next to the label shows "lo – hi".
// Both keep the native inputs, so callers read `.value` and listen for `input` as usual.

function fill(input) {
  const min = Number(input.min);
  const max = Number(input.max);
  input.style.setProperty('--fill', `${((Number(input.value) - min) / (max - min)) * 100}%`);
}

function initSingle(input) {
  const out = document.getElementById(input.dataset.out);
  const update = () => {
    if (out) out.textContent = input.value;
    fill(input);
  };
  input.addEventListener('input', update);
  update();
}

function initPair(box) {
  const [lo, hi] = box.querySelectorAll('input[type="range"]');
  const out = box.parentElement.querySelector('.range-out');
  const min = Number(lo.min);
  const span = Number(lo.max) - min;
  const update = (moved) => {
    if (Number(lo.value) > Number(hi.value)) {
      if (moved === lo) lo.value = hi.value;
      else hi.value = lo.value;
    }
    box.style.setProperty('--lo', `${((Number(lo.value) - min) / span) * 100}%`);
    box.style.setProperty('--hi', `${((Number(hi.value) - min) / span) * 100}%`);
    // Keep the handle that was moved last on top, so a pair at the same value stays draggable.
    lo.style.zIndex = moved === lo ? 2 : 1;
    hi.style.zIndex = moved === lo ? 1 : 2;
    if (out) out.textContent = lo.value === hi.value ? lo.value : `${lo.value} – ${hi.value}`;
  };
  lo.addEventListener('input', () => update(lo));
  hi.addEventListener('input', () => update(hi));
  update(hi);
}

export function initSliders(root = document) {
  root.querySelectorAll('input[type="range"][data-out]').forEach(initSingle);
  root.querySelectorAll('.range2').forEach(initPair);
}
