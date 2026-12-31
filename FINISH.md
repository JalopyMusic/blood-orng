# When the sound is ready

Your person may never have made a plug-in. Ask them about taste, never about compilers.

1. Run `sh build.sh` without `--build-only`. Look at `build/hear/picture.png` yourself, without opening a window on their screen. An instrument has none. Repair every LOOK line, or say why it is meant to be so.
2. Tell your person in plain words what they have, and give them the two sounds from `build/hear` to compare, or the one sound of an instrument. No file talk beyond that. If they have a recording of their own, a guitar or a drum loop, `sh hear.sh their-file.wav` plays that through the plug-in.
3. Say which of their music programs can load it, and what nobody has tried yet.
4. End with a question: which of the two sounds they like better, or how they like the one sound of an instrument, and what bothers them. If a music program was found, offer to put it in there. If the build also names something that can use the screen, offer to have it tried there the way a musician would. Say that this uses their screen for some minutes, that the maker of that tool sees the screen, and that it may count against their plan. Wait for the yes, and have private windows closed first.
5. Give a screen helper a person and a goal, no clicks: "You make music at home. Load it on a drum loop, make the drums better, compare it on and off, save, close, open the project again. Tell me what confused you and whether your settings came back." With two versions, do not say which is new.
6. Write what they want for the sound and what you learned into NOTES.md. No names, nothing private: it goes along when the project is shared. If the kit got in your way, `sh report.sh` writes a report without names, paths or code. Add one sentence, show it to them, and they decide about posting it.
7. If your person wants to pass it on or sell it, run `sh pack.sh` on a Mac instead of packing by hand, and read [SELLING.md](SELLING.md) first. Write `ABOUT.txt` beforehand: what it does and each knob in one line, for the person who gets it. If you made up the names of the plug-in or its maker, say so and ask for theirs. Never leave our name there as the maker. The certificate and its password are theirs: ask only for the two names that `pack.sh` takes.

`sh build.sh` ends with two sounds (an instrument gives one), a picture (not for an instrument) and lines that begin with LOOK. `sh next.sh` lists the programs found on this computer that can help. Both send nothing and open nothing. On Windows `.\build.cmd` writes the same two sounds and the picture. `get.sh`, `hear.sh`, `next.sh` and `report.sh` are for Mac and Linux.

For an Audio Unit on a Mac run `sh au.sh`, outside your sandbox if you have one, with the permission your tool needs. Exit 3 and `NOT TESTED` mean that the sandbox kept macOS from loading any Audio Unit, not that yours is bad.
