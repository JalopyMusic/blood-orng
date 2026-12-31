'use strict';
const sliders = [...document.querySelectorAll('input')];
const swap = document.querySelector('button');
let last;
sliders.forEach((slider, index) => {
    let held = false;
    function release() {
        if (held) orng.end(index);
        held = false;
    }
    slider.onpointerdown = e => {
        if (!e.isPrimary || e.button !== 0 || held) return;
        held = true;
        slider.setPointerCapture(e.pointerId);
        orng.begin(index);
    };
    slider.oninput = () => {
        if (!held) orng.begin(index);
        orng.change(index, slider.valueAsNumber);
        if (!held) orng.end(index);
    };
    slider.onlostpointercapture = slider.onpointercancel = slider.onblur = release;
    slider.ondblclick = () => {
        orng.begin(index);
        orng.change(index, last.controls[index].start);
        orng.end(index);
    };
});
swap.onclick = () => {
    orng.begin(2);
    orng.change(2, 1 - last.controls[2].value);
    orng.end(2);
};
orng.watch(state => {
    last = state;
    sliders.forEach((s, i) => {
        const p = state.controls[i];
        s.disabled = !p.enabled;
        s.value = p.value;
        s.setAttribute('aria-label', p.name);
        s.setAttribute('aria-valuetext', p.text);
        s.previousElementSibling.value = p.text;
    });
    swap.disabled = !state.controls[2].enabled;
    swap.setAttribute('aria-pressed', state.controls[2].value === 1);
    const level = state.meters[0] || 0;
    document.querySelector('meter').value = level;
    document.querySelector('#level').value = level > 0 ? (20 * Math.log10(level)).toFixed(1) + ' dB' : '−∞ dB';
});
