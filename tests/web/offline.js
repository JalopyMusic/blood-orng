// Executed by the test host in the page world. Only the loopback witness is addressed.
const failed = [];
const denied = new Set();
document.addEventListener('securitypolicyviolation', e => denied.add(e.effectiveDirective));
// Local layout must work, while neither CSS resource may reach the listener.
const sheet = document.createElement('style');
sheet.textContent = '@import url("' + url + 'import"); #cssProbe { position:fixed; top:17px }';
document.head.appendChild(sheet);
const box = document.createElement('div');
box.id = 'cssProbe';
box.setAttribute('style', 'left:279px;width:8px;height:8px;background-image:url("' + url + 'paint")');
document.body.appendChild(box);
const rect = box.getBoundingClientRect();
if (rect.left !== 279 || rect.top !== 17) failed.push('inline layout');
const requests = ['img','script','iframe','link'].map(tag => new Promise(resolve => {
    const item = document.createElement(tag);
    item.onload = () => { if (tag !== 'iframe') failed.push(tag); resolve(); };
    item.onerror = () => resolve();
    if (tag === 'link') { item.rel = 'stylesheet'; item.href = url + tag; }
    else item.src = url + tag;
    document.body.appendChild(item);
    setTimeout(resolve, 500);
}));
requests.push(fetch(url + 'fetch').then(() => failed.push('fetch'), () => {}));
requests.push(fetch('owb://bundle/unknown').then(() => failed.push('unknown'), () => {}));
if (navigator.sendBeacon(url + 'beacon', 'test')) failed.push('beacon');
for (const key of ['RTCPeerConnection','WebSocket','Worker','SharedWorker','open']) {
    if (typeof window[key] !== 'undefined') failed.push(key);
}
const empty = document.createElement('iframe');
document.body.appendChild(empty);
for (const rel of ['preconnect','dns-prefetch']) {
    const item = document.createElement('link');
    item.rel = rel;
    item.href = url;
    document.head.appendChild(item);
}
await Promise.all(requests);
try {
    if (typeof empty.contentWindow?.RTCPeerConnection !== 'undefined') failed.push('subframe');
} catch {}
await new Promise(resolve => setTimeout(resolve, 100));
// Staying on the same page is not enough. The listener must see no connection.
const link = document.createElement('a');
link.href = url + 'leave';
link.textContent = 'Outside';
document.body.appendChild(link);
let cancelled = false;
link.addEventListener('click', event => { cancelled = event.defaultPrevented; });
link.click();
if (!cancelled) failed.push('link click');
await new Promise(resolve => setTimeout(resolve, 100));
return {failed, denied:[...denied]};
