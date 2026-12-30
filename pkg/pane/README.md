# A page as the window of a plug-in

[`orng.page`](../page) makes a window from one function. This package puts it
into a plug-in: the first numbers in `p.v` are the host's parameters, in the
order of `CONTROLS`. What the hand changes there reaches the host as begin,
change and end. So it is saved with the song, and undo and automation work.

    python3 new.py ../mypatch "My Patch" "Your Name" com.yourname.mypatch --from patchbay
    cd ../mypatch
    sh build.sh     # the VST3, tried without a music program
    sh look.sh      # pictures of the window at three sizes, and a hand on its knobs

That is [examples/patchbay](../../examples/patchbay): a drive and an echo whose
cables say what goes where. `window.blood` is the window, `editor.blood` the
eight functions every plug-in with a page exports.

```blood
fn pane() -> orng.pane.Pane {
    orng.pane.Pane { width: 800.0, height: 480.0, spans: [1.0, 10.0], own: [0.0], window: page }
}
```

- `spans` says how far each parameter goes in `p.v`. The host keeps 0 to 1. Give
  1 for a knob, a switch or a cable, 3 for a choice of four, 10 for a place
  across ten units. A place on a grid comes back as the same number.
- `own` are numbers after the parameters, such as which box is chosen. They live
  as long as the window is open and are not saved.
- A box that moves changes two parameters, and a music program may undo them one
  after the other.
- A plug-in of this kit has at most 256 parameters. A board with 4 boxes, 7
  cables and 3 knobs takes 19 of them, with Bypass. A song of many clips does
  not fit.

**What nobody has tried yet.** A person with VoiceOver, a touch screen, and
Windows and Linux. On Linux a plug-in of this kit has no window of its own.
