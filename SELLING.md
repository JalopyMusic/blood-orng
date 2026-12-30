# From a working build to something you can sell

ORNG, Blood and Steinberg's VST 3 interface are under the MIT license. You may sell what you make and keep your source to yourself. The notices are inside every bundle. Leave them there.

## Give it to a friend today

```sh
sh pack.sh
```

This builds for Apple silicon and Intel, checks the build and writes `build/NAME VERSION.zip` with the VST3, the Audio Unit for Logic and GarageBand and a page for your friend. Apple does not know you yet, so macOS normally refuses the plug-in until your friend pastes one line into Terminal. The page has the line. A friend may do that for you. A customer will not.

## Sell it for the Mac

You need a paid membership in the [Apple Developer Program](https://developer.apple.com/programs/). Customers see the name of the member in the installer. If you join as a person, that is your own full name. A company account shows the company. Then do these steps once:

1. In Xcode open Settings > Accounts, sign in, choose your team, then Manage Certificates. Add **Developer ID Application** and **Developer ID Installer**. Only the account holder can add them.
2. Make an [app-specific password](https://support.apple.com/102654) for your Apple Account.
3. Store it in your keychain. The command asks for the password, so it never stands in a file or in your shell's history:

   ```sh
   xcrun notarytool store-credentials my-notary --apple-id YOU@EXAMPLE.COM --team-id AB12CD34EF
   ```

`security find-identity -v` lists your certificates. Take the part after `Developer ID Application: `, with the letters in brackets. Then, for every version:

```sh
sh pack.sh --certificate "Jane Doe (AB12CD34EF)" --notary my-notary
```

You get `build/NAME VERSION.pkg`. It opens with a double click, asks for the Mac's password and puts the VST3 and the Audio Unit where every music program looks. Do the first run yourself, sitting at the Mac: macOS asks whether the certificate may be used, and Always Allow ends the questions. Over SSH or with an agent nobody sees that window, and signing seems to hang. If Apple refuses it, `pack.sh` prints Apple's reasons and leaves you nothing to send.

Is the certificate on another Mac? Build here with `sh pack.sh`, copy the whole folder there and add `--as-built` to the line above.

`pack.sh` takes no password and no key. If an agent works for you, do steps 1 to 3 yourself and give it only the two names.

## Before the first customer

- **Version.** It stands once, in `starter/package.blood`. Raise it for every build that leaves your computer. The music program and the installer show it.
- **Names.** Search the plug-in's name and yours with the word "plug-in", and in the trademark register of your country. After the first sale never change the class IDs, the control IDs, the bundle identifier or, for the Audio Unit, `maker` in `au.sh`, or saved songs lose the plug-in.
- **Another Mac.** Send the file to yourself, download it there in a browser and install it. Only a downloaded file gets Apple's full check. On your own Mac first take your test copy out of `~/Library/Audio/Plug-Ins`: the installer puts the plug-in into `/Library`, and with two copies the music program may load the old one.
- **A real song.** Load it, move every knob, save, quit, open again.
- **Say what it does not do.** In Logic and GarageBand your customers get the Audio Unit, and [nobody has tried ours there yet](https://github.com/JalopyMusic/blood-orng#build-an-audio-unit). Try it before you promise it. If `sh au.sh` refuses your plug-in, `sh pack.sh --vst3-only` packs it without, and the page for your friend says so. The Audio Unit shows the controls of the music program, not a window of your own.
- **The word VST.** Steinberg has [rules for the name and the logo](https://steinbergmedia.github.io/vst3_dev_portal/pages/VST+3+Licensing/Usage+guidelines.html). Read them before you print either on a page.

## What is not here yet

Installers for Windows and Linux: send the `.vst3` from `build/` in a zip and say where it goes. On Windows, SmartScreen and Defender may object to what is not signed. Licence keys, a shop and updates are yours to choose.
