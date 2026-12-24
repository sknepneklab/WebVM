// The tools, in the order of the toolbar. To add one, write an object like
// those in the other files of this folder and list it here.
//
// A tool is an object with
//   id, icon, label, key         how it appears in the toolbar, and its key on the keyboard
//   help                         what to do with it, shown while it is in use
//   available(app)               optional; returns a reason if it is of no use for the present tissue
//   click(p)                     the pointer went down and up in one place
//   start(p), drag(p), end(p)    optional; start returns true if the tool takes the drag, otherwise the picture moves
//   cancel()                     optional; returns true if there was something to give up
//   paint(ink, viewer, p)        optional; draws on the picture. p is null if the pointer is elsewhere
// p has the place on screen (sx, sy) and in the tissue (x, y), the places in
// the lists of the cell and the junction under the pointer, or -1, and shift.

import { cut, remove } from './cut.js';
import { divide } from './divide.js';
import { add, flip, fuse, grow } from './click.js';
import { lasso, look } from './select.js';

export const makeTools = (app) => [look, lasso, null, cut, divide, remove, grow, fuse, flip, add].map((make) => make && make(app));
