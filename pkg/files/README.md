# One file from the person, with the system's own dialog

For the window of a plug-in, on Mac and Windows. On Linux `ask` gives 0 for now.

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

- **The kit never calls you.** An answer waits until your window asks, so it cannot reach a window that the host has taken away. `forget` closes the dialog and throws its answer away.
- **`forget` is a duty, not a courtesy.** Call it in `orng_window_close`, whoever closed the window. Without it the dialog stays on the screen, and on the Mac no other one opens until the music program is started again.
- **All three calls belong to the window's thread,** never to the sound. On the Mac `ask` waits until macOS has made its panel, which can take a second or more the first time. Call it from a click.
- One ticket at a time for a plug-in, also with several windows. A second `ask` gives 0 until the first ticket is answered or forgotten. On Windows a forgotten dialog closes a moment later on its own thread, so a new one can open while the old one is still going.
- **Read the file into your song.** A host in a sandbox may lose the right to read it when it quits, and a song that travels to another computer does not find it there.
- Add `Dep { name: "orng.files", allow_ffi: true }` to your package, and `pkg/files` to the workspace of a project made with `new.py`.

`sh tests/files/run.sh NEW-FOLDER` uses it as a window does and answers the dialog itself: cancel, a file, a window that closes, and a plug-in that is unloaded right after its window and loaded again. It takes over the desktop for half a minute and needs the right to press keys, so run it in a guest. For Windows the program is `tests/files/windows.c`.
