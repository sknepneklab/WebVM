// The page's side of the worker. Commands return promises that fail with the engine's own words.

export class EngineClient {
  constructor({ onFrame, onCrash }) {
    this.pending = new Map();
    this.next = 1;
    this.worker = new Worker(new URL('./worker.js', import.meta.url), { type: 'module' });
    this.ready = new Promise((resolve) => { this.resolveReady = resolve; });
    this.worker.onmessage = ({ data }) => {
      if (data.type === 'frame') onFrame(data);
      else if (data.type === 'ready') this.resolveReady();
      else if (data.type === 'reply') {
        const { resolve, reject } = this.pending.get(data.id);
        this.pending.delete(data.id);
        if (data.error) reject(new Error(data.error));
        else resolve(data.value);
      }
    };
    this.worker.onerror = (event) => onCrash(event.message || 'The engine could not be loaded.');
  }

  send(type, payload) {
    const id = this.next++;
    this.worker.postMessage({ type, id, payload });
    return new Promise((resolve, reject) => this.pending.set(id, { resolve, reject }));
  }

  /** Tell the worker that the last frame is on screen, so it may go on. */
  drawn() {
    this.worker.postMessage({ type: 'drawn' });
  }
}
