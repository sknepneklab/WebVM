// The examples, in the order of the menu. To add one, copy a file in this
// folder, change it, and list it here.
//
// Each example has
//   scene   settings that differ from the defaults in js/scene.js
//   guide   text for the Guide tab. It may contain markup, since it ships with the page
//     tries   buttons: { label, set: { 'mechanics.p0': 3.4 }, run(app) }. set changes settings, run does anything else
//   open(app)   optional, called once the tissue is there

import centres from './centres.js';
import crawling from './crawling.js';
import free from './free.js';
import order from './order.js';
import rheology from './rheology.js';
import rigidity from './rigidity.js';
import streak from './streak.js';
import t1 from './t1.js';
import wound from './wound.js';
import yielding from './yielding.js';

export const EXAMPLES = [free, rigidity, crawling, centres, order, t1, rheology, yielding, wound, streak];
