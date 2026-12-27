// The order of cell shapes. The engine gives ten numbers per cell: the real and the imaginary part of
// q exp(i p theta) for p = 2, 3, 4, 5 and 6. See engine/src/order.hpp. Used by the page and by the worker.

export const PS = [2, 3, 4, 5, 6];
export const P_NAMES = { 2: 'nematic', 3: 'triatic', 4: 'tetratic', 5: 'pentatic', 6: 'hexatic' };
export const subscript = (p) => '₀₁₂₃₄₅₆₇₈₉'[p];

const place = (k, p) => 10 * k + 2 * (p - 2);

/** How strong the order is, 0 to 1. NaN for a wound. */
export const strength = (order, k, p) => Math.hypot(order[place(k, p)], order[place(k, p) + 1]);

/** One of the p directions in which the cell points, as an angle from the x axis. */
export const direction = (order, k, p) => Math.atan2(order[place(k, p) + 1], order[place(k, p)]) / p;

/** Does anything on the page need the order of the cells? */
export const showsOrder = ({ cells, directors, graph }) => directors || cells === 'order' || ORDER_GRAPHS.includes(graph);
export const ORDER_GRAPHS = ['density', 'order', 'pair', 'decay'];

export const BINS = 200;           // for counting how often each strength occurs

/**
 * A smooth distribution from counts in equal bins between 0 and 1: each value becomes a Gaussian. Its width follows
 * Scott's rule for the number of cells, because the same cells at another time are not new cells. It has a limit,
 * because the rule is made for one peak: hexagons among other polygons give two, and it would smear them out. What
 * would lie below 0 or above 1 is folded back.
 */
export function density(counts, deviation, cells) {
  const total = counts.reduce((a, b) => a + b, 0), width = Math.min(0.04, Math.max(0.01, deviation * cells ** -0.2)), n = 100;
  const x = Array.from({ length: n + 1 }, (_, i) => i / n), y = x.map(() => 0);
  const bell = (d) => Math.exp((-d * d) / (2 * width * width));
  counts.forEach((count, b) => {
    if (!count) return;
    const at = (b + 0.5) / counts.length;
    for (let i = 0; i <= n; i++) y[i] += count * (bell(x[i] - at) + bell(x[i] + at) + bell(2 - x[i] - at));
  });
  return { x, y: y.map((v) => v / (Math.max(1, total) * width * Math.sqrt(2 * Math.PI))) };
}
