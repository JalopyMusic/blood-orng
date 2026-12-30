# Report a way to harm people

Use the [private form](https://github.com/JalopyMusic/blood-orng/security/advisories/new), not an issue. Say what somebody could do, which file it is in and the shortest way to show it. If a tool found it, try it yourself first and say so.

We read every report there and tell you whether we could see it ourselves. When it is repaired we name you in the fix, unless you would rather not be named. There is no reward money.

The newest commit of `main` is the version we repair. ORNG runs native code inside a DAW, so anything that lets a project file, a preset, a MIDI file or a host's odd calls write outside their memory counts. So does anything in this repository that would run on your computer without you asking for it.
