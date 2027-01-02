# Hear Glint on Windows 11

Glint is a VST3 instrument for a 64-bit x86 host. Its Brightness knob changes the sound as you hold a note. The build also makes Stairwell, a stereo echo, and a twelve-second recording of both.

## Once per computer

Use a local drive. You need these tools to build. To run a finished plug-in you need the [Visual C++ x64 runtime](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist), which provides VCRUNTIME140.dll.

1. Install [Git for Windows](https://gitforwindows.org/) and [64-bit Python 3.10 or newer](https://www.python.org/downloads/windows/). Include the Python launcher or add Python to PATH. If you have an older Git for Windows, update it to 2.56.0(2) or newer: with some older ones Blood cannot fetch a library from GitHub and says `unable to access 'NUL'`. Building a plug-in works with them, and `build.cmd` tells you if yours is one.
2. In [Visual Studio Build Tools](https://visualstudio.microsoft.com/downloads/#build-tools-for-visual-studio), select **Desktop development with C++**, including the x64 MSVC tools and the Windows 11 SDK. Use [LLVM for Windows x64](https://github.com/llvm/llvm-project/releases) with Clang 16 or later and LLD. Put its `bin` directory on PATH. The build also looks for Visual Studio's bundled LLVM. We tested Visual Studio 2022 and LLVM 21.1.8. Installing system tools can require an administrator.
3. Extract the [Blood 0.0.30 x64 ZIP](https://github.com/anomalyco/blood/releases/download/v0.0.30/blood-0.0.30-windows-x86_64.zip) into a folder you own. Keep `bin`, `share` and the notices together. Add its `bin` directory to your user PATH. Open a new terminal.

Check the archive with PowerShell before extracting it.

```powershell
Get-FileHash .\blood-0.0.30-windows-x86_64.zip -Algorithm SHA256
```

Expected SHA-256 is `cd2afe5aeeb4a63d72cf7800b27bb349a99b069ddbae7592852778dbf9fddbec`.

## Build and listen

In PowerShell, from a folder where you can create files, run

```powershell
git clone https://github.com/JalopyMusic/blood-orng.git
cd blood-orng
.\build.cmd --listen
```

In an existing clone just run `.\build.cmd --listen`. It checks the tools, builds offline and compares the saved and reopened audio. There is no installer, elevation or audio playback. Look for **Two processes, two block sizes, identical audio.**

- Play `build\listen\open.wav` to hear the reference.
- Add the full path of `build\listen` to your DAW's VST3 scan folders. Rescan. Insert **Glint** on an instrument track, send it MIDI and add **Stairwell** after it. Hold a note and drag Brightness up. The moon fills as the sound gets brighter.
- For a host with fixed scan folders, copy the complete `glint.vst3` and `stairwell.vst3` folders to `%LOCALAPPDATA%\Programs\Common\VST3` if the host supports the per-user location. Keep each folder name and its Contents directory intact. The file under `x86_64-win` needs its own `Resources\engine.dll`.

For the stereo starter, run `.\build.cmd`. It writes `build\dualgain.vst3` after checking save and recall in separate processes. Add `--test` for the expected sound, or use `--build-only` for a quick build without the check, in `build\preview`. The same commands work in a new effect made with `new.py`.

For a CLAP plug-in run `.\build.cmd --clap`. It writes `build\dualgain.clap`, one file, after a small host has compared every sample and the saved bytes with the VST3. Look for **Same samples and the same saved bytes as the VST3.** Its licenses are in `build\dualgain.clap.licenses`.

## Open Glint in Helio

We tried [Helio 3.18 portable for Windows x64](https://helio.fm/). You can check the editor without playing a note.

1. Click **Studio** to return home. Click it again and choose **Orchestra pit**. Choose **Scan custom plugin folder** and select the folder containing `glint.vst3`.
2. Under **Available audio plugins** select **Glint**. Click **Glint** in the top bar and choose **Create new instrument**. It appears under **Instruments on stage**.
3. Start a new project. Open the **Track 1** menu and pick **Set instrument** → **Glint**. Press F4 to open its window. Drag the knob up or down.
4. Save your work and quit. Restart Helio in the same workspace, return to the track and press F4. Compare the percentage with the one you saved. See [what we saw](HOSTS.md#windows-11-x64-desktop).

## If something stops

- The Steinberg validator we tested could not open plug-ins in paths containing non-ASCII letters, even its own ADelay. If you see a LoadLibraryW error, copy the whole bundle to an ASCII-only path for validation. Glint loaded from the original folder in the offline host and DawDreamer.
- Close the DAW and its scanner before rebuilding. The engine stays mapped until the process exits so a host thread can finish safely. A failed build can leave the last good bundle in place.
- Do not build in a folder with a percent sign in its name. The linker stops there with "no such file or directory".
- Prefer a short path on a local disk. For OneDrive make the source available offline or clone outside the synced folder. Paths with spaces and non-ASCII characters work in the local test. Live synchronization and online-only files have not been tested.
- The bundles are unsigned local builds. Check the source, archive hash and any Windows Security report. Keep Defender and SmartScreen enabled. If a policy blocks a tool or a DLL, use a permitted development folder or ask your administrator. Do not add a scanner exclusion.
- These tests do not establish compatibility with ARM, older CPUs, every desktop DAW or distribution signing.

## Check a change

Run `.\build.cmd --check` in the full repository. It covers the native source count, the host's answers to a misbehaving plug-in, lint, native tests, recall, stereo samples, unloading, the two plug-ins, the game input model, all the programs in `checks`, and Stairwell, Glint and a tape recorder as CLAP plug-ins beside their VST3.

For the editor run `py -3 -I tests\window\windows.py build\listen\glint.vst3` after building Glint. If you installed Python without the launcher, replace `py -3` with `python`. A hidden Windows host requests 100%, 150% and 200% via [IPlugViewContentScaleSupport](https://steinbergmedia.github.io/vst3_dev_portal/pages/Technical%2BDocumentation/Change%2BHistory/3.6.6/IPlugViewContentScaleSupport.html). It compares each pixel of the child window to Blood's drawing before and after a drag, and checks the automation calls. This exercises host scaling without changing the desktop DPI.

Build Duet with `.\build.cmd --duet`. Run `py -3 -I tests\window\windows.py build\duet.vst3` to try both knobs and the switch. Each test uses the plain drawing DLL beside the build output as a reference. Leave it in the build folder. A finished VST3 needs only its own folder.
