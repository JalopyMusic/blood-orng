'use strict';

// Keep these in the order of KEYS and DRUMS in starter/main.blood.
const drums = [
    [36, 'Kick'], [38, 'Snare'], [39, 'Clap'], [37, 'Rim'],
    [42, 'Hat'], [46, 'Open hat'], [45, 'Tom'], [56, 'Cowbell']
];
const hit = document.querySelector('#hit');
const meter = document.querySelector('meter');

function pad(key, name) {
    const button = document.createElement('button');
    button.textContent = name;
    button.dataset.key = key;
    document.querySelector('#pads').append(button);
    let pointer;
    function release(event) {
        if (pointer === undefined || (event.pointerId !== undefined && event.pointerId !== pointer)) return;
        pointer = undefined;
        button.classList.remove('down');
        orng.note(key, 0);
    }
    button.onpointerdown = event => {
        if (event.button !== 0 || pointer !== undefined) return;
        pointer = event.pointerId;
        if (event.isTrusted) button.setPointerCapture(pointer);
        button.classList.add('down');
        orng.note(key, 0.9);
    };
    button.onpointerup = button.onpointercancel = button.onlostpointercapture = release;
    window.addEventListener('blur', release);
    // Keyboard and accessibility clicks have no preceding pointer press.
    button.onclick = event => {
        if (event.detail === 0 && pointer === undefined) {
            orng.note(key, 0.9);
            orng.note(key, 0);
        }
    };
}
drums.forEach(([key, name]) => pad(key, name));

function knob(index) {
    const root = document.querySelector('#knob').content.cloneNode(true);
    const input = root.querySelector('input');
    const title = root.querySelector('span');
    const value = root.querySelector('output');
    document.querySelector('#knobs').append(root);
    let drag;
    function release(event) {
        if (!drag || (event.pointerId !== undefined && event.pointerId !== drag.id)) return;
        drag = undefined;
        orng.end(index);
    }
    input.onpointerdown = event => {
        if (event.button !== 0 || drag) return;
        event.preventDefault();
        input.focus();
        if (event.isTrusted) input.setPointerCapture(event.pointerId);
        drag = {id:event.pointerId, y:event.clientY, start:input.valueAsNumber};
        orng.begin(index);
    };
    input.onpointermove = event => {
        if (drag && event.pointerId === drag.id) {
            const v = drag.start + (drag.y - event.clientY) / 180;
            orng.change(index, Math.max(0, Math.min(1, v)));
        }
    };
    input.onpointerup = input.onpointercancel = input.onlostpointercapture = input.onblur = release;
    window.addEventListener('blur', release);
    // Native range input supplies arrow keys and accessibility adjustments.
    input.oninput = () => {
        if (drag) return;
        orng.begin(index);
        orng.change(index, input.valueAsNumber);
        orng.end(index);
    };
    return control => {
        title.textContent = control.name;
        input.disabled = !control.enabled;
        input.value = control.value;
        input.setAttribute('aria-label', control.name);
        input.setAttribute('aria-valuetext', control.text);
        input.parentElement.style.setProperty('--arc', control.value * 270 + 'deg');
        value.value = control.text;
    };
}

const knobs = [0, 1, 2, 3].map(knob);
orng.watch(({controls, meters}) => {
    knobs.forEach((show, i) => show(controls[i]));
    // Only the engine can light the meter. A note from the track lights it too.
    meter.value = Math.max(0, ...meters.slice(0, drums.length));
    const last = Math.floor(meters[drums.length] || 0);
    hit.value = last ? drums[last - 1][1] : '—';
});
