// The worker of the page in Node, for tests of what the page exports.

/** Start the worker. Returns send(type, payload), which works like that of the page. */
export async function startWorker() {
  const pending = new Map();
  let next = 1, ready;
  const started = new Promise((resolve) => { ready = resolve; });
  globalThis.onmessage = null;
  globalThis.postMessage = (message) => {
    if (message.type === 'ready') ready();
    if (message.type !== 'reply') return;
    const { resolve, reject } = pending.get(message.id);
    if (message.error) reject(new Error(message.error));
    else resolve(message.value);
  };
  await import('../docs/js/worker.js');
  await started;
  return (type, payload) => new Promise((resolve, reject) => {
    pending.set(next, { resolve, reject });
    globalThis.onmessage({ data: { id: next++, type, payload } });
  });
}
