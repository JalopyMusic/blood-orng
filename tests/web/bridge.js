const assert = require('node:assert/strict');
const vm = require('node:vm');
const fs = require('node:fs');
const src = fs.readFileSync('pkg/web/bridge.js', 'utf8');
async function run() {
    const sent = [], port = { postMessage(m) { sent.push([...m]); } };
    const window = {webkit:{messageHandlers:{owb:port}}};
    vm.runInNewContext(src, {window});
    const reply = window.owbReply;
    const state = window.owbState;
    const api = window.orng, frames = [];
    api.watch(s => frames.push(s));
    assert.deepEqual(sent.shift(),[1,0,0,0]);
    reply(1,true);
    state({controls:[]});
    assert.equal(frames.length,1);
    assert.equal(await api.begin(-1),false);
    assert.equal(await api.begin(true),false);
    assert.equal(await api.change(2,NaN),false);
    const calls = [api.begin(2),api.change(2,.1),api.change(2,.3),api.change(2,.8),api.end(2)];
    assert.deepEqual(sent.shift(),[2,1,2,0]);
    reply(1,true);
    assert.equal(sent.length,0);
    reply(2,true);
    assert.deepEqual(sent.shift(),[3,2,2,.8]);
    reply(3,true);
    assert.deepEqual(sent.shift(),[4,3,2,0]);
    reply(4,true);
    assert.deepEqual(await Promise.all(calls),[true,false,false,true,true]);
    const refused=[api.begin(0),api.change(0,.8),api.end(0)];
    assert.deepEqual(sent.shift(),[5,1,0,0]);
    reply(5,false);
    assert.deepEqual(await Promise.all(refused),[false,false,false]);
    assert.equal(sent.length,0);
    for (const args of [[-1,1],[128,1],[1.2,1],[1,NaN],[36,-1],[36,1.2],[true,1]])
        assert.equal(await api.note(...args),false);
    const held=[api.begin(1),api.note(127,.75),api.note(0,1),api.note(127,0),
                api.note(0,0),api.change(1,.25),api.end(1)];
    for (const msg of [[6,1,1,0],[7,8,127,.75],[8,8,0,1],[9,8,127,0],
                       [10,8,0,0],[11,2,1,.25],[12,3,1,0]]) {
        assert.deepEqual(sent.shift(),msg);
        assert.equal(sent.length,0);
        reply(msg[0],msg[0]!==8);
    }
    assert.deepEqual(await Promise.all(held),[true,true,false,true,true,true,true]);
}
const alarm = setTimeout(() => { throw Error('Reply missing'); }, 2000);
run().then(()=>{ clearTimeout(alarm); console.log('Mac page messages passed'); });
