# A file to open or to save, with the system's own dialog

For the window of a plug-in, on Mac and Windows. On Linux `ask` and `save` give 0 for now.

```blood
// A click on Load. Keep the ticket with your window, and ask for a WINDOW_FRAME while it is not 0.
if ticket == 0 {
    ticket = orng.files.ask("Open a sound", "wav aif flac")
    if ticket != 0 { reply.again = 1 }
}

// At each WINDOW_FRAME while the ticket is not 0:
match orng.files.answer(ticket) {
    .Waiting => reply.again = 1
    .Cancelled => ticket = 0
    .Picked(path) => { ticket = 0; load(path) }
}

// When your window closes, always:
orng.files.forget(ticket)
```

To save, ask where, and write the file yourself:

```blood
if ticket == 0 {
    ticket = orng.files.save("Save the beat", song_name, "wav", "") // the name without its ending
    if ticket != 0 { reply.again = 1 }
}
// Then the same answer at each WINDOW_FRAME, and the same forget. Here .Picked(path) is where the file goes.
```

- **`.Picked` after `save` means yes.** The panels of macOS 15 and Windows 11 put the ending you gave there, also when the person types another: `beat.mp3` came back as `beat.mp3.wav`. Take the path as it comes and write the kind you named. If a file lies there already, the system has asked the person whether to replace it. Nothing is written or deleted for you. Have the whole file ready first and write it to that very path: a host in a sandbox may touch no other.
- The last value of `save` is the folder where the dialog begins, as a whole path of the kind that `answer` gives. The kit does not make it. If it is not there, or on Windows not on a drive with a letter, or with "", the system chooses. The person can go anywhere from there. To come back to where they went, keep the folder of the last answer and give that.
- Signs that a file name cannot have, as in "4/4: why?", become a line in the name that is offered. A song called "NUL" or "COM1" is offered as `NUL-` or `COM1-`, because Windows keeps those names for devices. A person can still type one. On Windows 11 `NUL.wav` came out as an ordinary file. Microsoft says that Windows can take it for the device, and then nothing is saved. We have not tried Windows 10. So look after writing whether the file is there and as long as it should be, and tell the person if not.
- **The kit never calls you.** An answer waits until your window asks, so it cannot reach a window that the host has taken away. `forget` closes the dialog and throws its answer away.
- **`forget` is a duty, not a courtesy.** Call it in `orng_window_close`, whoever closed the window. Without it the dialog stays on the screen, and on the Mac no other one opens until the music program is started again.
- **All these calls belong to the window's thread,** never to the sound. On the Mac `ask` and `save` wait until macOS has made its panel, which can take a second or more the first time. Call it from a click.
- One ticket at a time for a plug-in, also with several windows. A second `ask` or `save` gives 0 until the first ticket is answered or forgotten. On Windows a forgotten dialog closes a moment later on its own thread, so a new one can open while the old one is still going.
- **Read a file you open into your song.** A host in a sandbox may lose the right to read it when it quits, and a song that travels to another computer does not find it there.
- Add `Dep { name: "orng.files", allow_ffi: true }` to your package, and `pkg/files` to the workspace of a project made with `new.py`.

`sh tests/files/run.sh NEW-FOLDER` uses it as a window does and answers the dialog itself: cancel, a file, a new name, a folder to begin in, another ending, a window that closes, also while the system asks about replacing a file, and a plug-in that is unloaded right after its window and loaded again. It takes over the desktop for a minute and needs the right to press keys, so run it in a guest. For Windows the program is `tests/files/windows.c`.
