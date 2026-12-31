// A page has one subscriber and at most one unanswered message.
(() => {
    'use strict';
    const port = window.webkit.messageHandlers.owb;
    const queue = [];
    let next = 0, current, held = -1, watch;
    function send() {
        while (!current && queue.length) {
            const m = queue.shift();
            if (m.op >= 1 && m.op <= 3 && (m.op === 1 ? held !== -1 : held !== m.index)) {
                m.resolve(false);
                continue;
            }
            current = m;
            next = next % 2147483647 + 1;
            try { port.postMessage([next, m.op, m.index, m.value]); }
            catch { reply(next, false); }
        }
    }
    function reply(serial, ok) {
        if (!current || serial !== next || typeof ok !== 'boolean') return;
        const m = current;
        current = undefined;
        if (m.op === 1 && ok) held = m.index;
        if (m.op === 3 || (m.op === 2 && !ok)) held = -1;
        m.resolve(ok);
        send();
    }
    function request(op, index, value) {
        if (!Number.isInteger(index) || index < 0 || index >= (op === 8 ? 128 : 32) ||
            !Number.isFinite(value) || value < 0 || value > 1) return Promise.resolve(false);
        return new Promise(resolve => {
            const last = queue[queue.length - 1];
            if (op === 2 && last?.op === 2 && last.index === index) queue.pop().resolve(false);
            queue.push({op, index, value, resolve});
            send();
        });
    }
    function state(snapshot) { if (watch) watch(snapshot); }
    window.owbReply = reply;
    window.owbState = state;
    window.orng = Object.freeze({
        watch(fn) {
            if (watch || typeof fn !== 'function') throw new Error('Call watch once with a function');
            watch = fn;
            request(0, 0, 0);
        },
        begin: i => request(1, i, 0),
        change: (i, value) => request(2, i, value),
        end: i => request(3, i, 0),
        note: (key, velocity) => request(8, key, velocity)
    });
})();
