# Change something in ORNG

You need Git and [Blood 0.0.30](DETAILS.md#build-and-reopen-the-vst3-on-apple-silicon) on an Apple silicon Mac, Linux on x86_64 or arm64, or [Windows 11 x64](WINDOWS.md). If the README build worked, you are ready.

1. Fork the repository, clone your fork and make a branch.
2. Make one change. Small is good. A typo, a missing install step or a host you tried all count.
3. Pick **one number that should change**: a level in dB, an error in cents, a count, a time. `python3 give.py --new hiss` starts a small program in `checks/hiss` that prints it. See it say no before you repair anything. Nothing wrong, but nothing would notice if it broke? Then plant a fault and show that your program notices: `python3 give.py --help`.
4. Commit the repair and the program. In the message, say what was wrong and how a person notices it.
5. Run `python3 give.py hiss`. It measures without and with your change, runs the full checks (`sh check.sh`, or `.\build.cmd --check` on Windows), looks for private paths and addresses and writes the report. The measurement comes first and stops at once if something is wrong with it. The full checks then take three to five minutes on Linux and seven to twelve on a Mac or on Windows, measured on GitHub's machines. A busy or small computer needs longer, we have seen more than ten. Let them finish: a line every minute says that they are still running. It needs Python 3.9 or later and the network only to find your starting point, and **sends nothing**. Read it, then open the pull request with the three commands it prints.

A change of text only needs `python3 give.py --words`. For anything in `pkg/vst3/edge` also run `sh check.sh --window` on a Mac or the [window test](WINDOWS.md#check-a-change) on Windows. For anything in `pkg/au` or `tests/au` also run `sh check.sh --au` on a Mac. GitHub runs the same checks on a Mac, Linux and Windows after we have looked at your change and let them start.

## No patch, only an idea

Good. [Tell us](https://github.com/JalopyMusic/blood-orng/issues/new?template=idea.yml) what you are making and what is in the way. We answer with a design, a no with the reason, or our own patch with your name on it.

## You and your agent

Changes made with a coding agent are as welcome as those made by hand. Most of ORNG is made that way. Three things we ask, because a patch is quick to make and slow to check:

- **A person wants it.** You have read the report and can say in your own words what was wrong.
- **One change, one number.** Up to three open pull requests at a time.
- **Say what you did not check.** That costs you nothing with us. A claim that turns out untrue does.

Whoever sends it, we first describe the fault ourselves and write our own measurement. Then we run yours and ours, without and with the change, and answer with both numbers.

## What to expect from us

We answer every issue and pull request. The answer says what we ran and what we saw, or asks for the one thing we are missing. Our coding agents write most of them.

For a pull request the answer is a yes, a no with the reason, or the exact change that would make it a yes.

Your commit keeps your name as its author, and the release note says in your words what got better. If we have to finish your change ourselves, you stay on it as co-author.

## Where to start

Issues labelled [`good first issue`](https://github.com/JalopyMusic/blood-orng/labels/good%20first%20issue) name the files to look at and a check that fails today. Say you are taking one so two people do not do the same work. After a week without news it is free again.

Found a way to harm people who use ORNG? [Report it privately](https://github.com/JalopyMusic/blood-orng/security/advisories/new), not in an issue.

Trying a DAW that [HOSTS.md](HOSTS.md) does not list helps as much as code.

## Before you change more than a file or two

Open an issue first and describe the plug-in you are trying to make. [ROADMAP.md](ROADMAP.md) shows what we are working on and what we have not decided. [GOVERNANCE.md](GOVERNANCE.md) says how a decision is made.

## The code

- New code is Blood. Shell and Python are for tools. C is for tests, and for what Blood cannot do yet. Give the reason in [reasons.txt](tests/native/reasons.txt), `check.sh` asks for it.
- Nothing may allocate, lock or do I/O while a block is processed.
- A fix comes with a test that fails without it.
- Send only work you may give away. Do not copy from GPL code or from an SDK with other terms. Name a paper or measurement if your code rests on one.
- Keep recordings, projects, personal paths and account details out of commits and reports.

Contributions are under the repository's [MIT license](LICENSE), as [GitHub's terms](https://docs.github.com/en/site-policy/github-terms/github-terms-of-service#6-contributions-under-repository-license) already say. There is no agreement to sign. The kit sends nothing about you or your plug-ins to anyone, and changes that would are declined.
