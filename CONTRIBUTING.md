# Change something in ORNG

You need Git and [Blood 0.0.28](README.md#build-and-reopen-the-vst3-on-apple-silicon) on an Apple silicon Mac, Linux on x86_64 or arm64, or [Windows 11 x64](WINDOWS.md). If the README build worked, you are ready.

1. Fork the repository, clone your fork and make a branch.
2. Make one change. Small is good. A typo, a missing install step or a host you tried all count.
3. On Windows run `.\build.cmd --check` and, for editor changes, the [Windows window test](WINDOWS.md#check-a-change). On Mac or Linux run `sh check.sh` with Python 3.9 or later available as `python3`. It takes one to five minutes, longer on a Mac because it builds for both processors. It needs no network and opens no audio device. For anything in `pkg/vst3/edge` on a Mac, run `sh check.sh --window`. New code is Blood. If something needs C, the check asks for the reason in [reasons.txt](tests/native/reasons.txt).
4. Open a pull request. Say what you saw before and what you see now, with your system and host.

GitHub runs the same checks on a Mac, Linux and Windows after we have looked at your change and let them start. Send your own output all the same. We read it, then run the checks again on our side before anything is merged.

## What to expect from us

We answer every issue and pull request. The answer says what we ran and what we saw, or asks for the one thing we are missing. Our coding agents write most of them.

For a pull request the answer is a yes, a no with the reason, or the exact change that would make it a yes.

Your commit keeps your name as its author. If we have to finish your change ourselves, you stay on it as co-author.

## Where to start

Issues labelled [`good first issue`](https://github.com/JalopyMusic/blood-orng/labels/good%20first%20issue) name the files to look at and a check that fails today. Say you are taking one so two people do not do the same work. After a week without news it is free again.

Found a way to harm people who use ORNG? [Report it privately](https://github.com/JalopyMusic/blood-orng/security/advisories/new), not in an issue.

Trying a DAW that [HOSTS.md](HOSTS.md) does not list helps as much as code.

## Before you change more than a file or two

Open an issue first and describe the plug-in you are trying to make. [ROADMAP.md](ROADMAP.md) shows what we are working on and what we have not decided. [GOVERNANCE.md](GOVERNANCE.md) says how a decision is made.

## The code

- New code is Blood. Shell and Python are for tools. C is for tests, and for what Blood cannot do yet. Give the reason in tests/native/reasons.txt.
- Nothing may allocate, lock or do I/O while a block is processed.
- A fix comes with a test that fails without it.
- Send only work you may give away. Do not copy from GPL code or from an SDK with other terms. Name a paper or measurement if your code rests on one.
- Keep recordings, projects, personal paths and account details out of commits and reports.

Contributions are under the repository's [MIT license](LICENSE), as [GitHub's terms](https://docs.github.com/en/site-policy/github-terms/github-terms-of-service#6-contributions-under-repository-license) already say. There is no agreement to sign. The kit sends nothing about you or your plug-ins to anyone, and changes that would are declined.
