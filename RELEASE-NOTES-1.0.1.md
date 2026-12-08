# Big Red Racing fixes 1.0.1 - The "This Isn't A Virus" Release

A small tweak to some Big Red Launcher code to try to reduce antivirus false positives in 1.0.0. These concern the first-run setup script - nothing about how the game looks or plays has changed. The DOS patch is unchanged and stays at version 1.0.0: the version in this release is identical to the previous release and is included here in the name of completeness.

Please report anything that doesn't work in [Issues](https://github.com/reeshub/brrfix/issues).

| Download | For | Version |
|---|---|---|
| `big-red-launcher-1.0.1.zip` | The Windows version, on Windows 95 to 11, Linux and the Steam Deck (Proton) | Big Red Launcher 1.0.1 |
| `brr-dos-patch-1.0.0.zip` | The DOS version, on MS-DOS 6 and later, Windows 9x's MS-DOS Prompt and DOSBox | DOS patch 1.0.0 (unchanged) |

Neither download contains the game itself: both work on your own copy, patched to v2.25 with the official update.

## More details, please?

Well, on [VirusTotal](https://www.virustotal.com), 4 of 67 antivirus engines flag `big-red-launcher-1.0.0.zip` as a trojan, under generic names such as "BAT.Starter" (Bkav Pro, Dr.Web, Kingsoft and VBA32). Microsoft Defender, Kaspersky, ESET, Bitdefender, Avast, Malwarebytes and the other big names find nothing. It's a false positive: there's nothing harmful in 1.0.0 - if in doubt, feel free to check the source!

It turns out that the issue was the way `Install Game Files.bat` worked:

- it was a batch file that read itself and ran the PowerShell script tucked inside it, which is exactly how a lot of real malware hides what it does;
- it set every installed game file's date back to its original 1996 date, which antivirus software apparently flags as "timestomping" (often used by malware to hide the fact that files have been tampered with);
- and Big Red Launcher started it for you, so the test runs saw a program launch a hidden-looking script.

All three are gone in 1.0.1. If your antivirus quarantined any of 1.0.0's files, update to 1.0.1 (and restore or delete the quarantined copies as your antivirus allows). Sorry...

## Big Red Launcher 1.0.1

- **`Install Game Files` is now a plain PowerShell script, with no batch file.** `Install Game Files.ps1` does the work exactly as before: right-click it and choose *Run with PowerShell* (on Windows 11 this may be under *Show more options*). Double-clicking it just opens it in Notepad - that's Windows stopping scripts from running by accident - and its first lines say how to run it. When it's done, it waits for you to press Enter before closing its window.
- **No encoded data in the script.** The three small files the 1996 installer wrote (`DEFAULT.CFG`, `DIG.INI` and `VIDEO.BAT`) are now written from plain text you can read in the script.
- **The launcher no longer starts the installer itself.** If the game's files aren't in the `Game` folder, Big Red Launcher now tells you to run `Install Game Files.ps1` (in the same folder as `Big Red Racing.exe`), then start the game again.
- **Installed files keep the date they're installed,** rather than being set back to their 1996 dates. Big Red Launcher checks the files by their contents, never their dates, and the game doesn't mind either.
- The help file and `README.txt` are updated to match.

Everything else is as in [1.0.0](https://github.com/reeshub/brrfix/releases/tag/v1.0.0), whose notes list all the fixes and how to install.

## DOS patch 1.0.0

Unchanged.

## Updating from 1.0.0

Unzip `big-red-launcher-1.0.1.zip` over your Big Red Launcher folder: your `Game` and `Music` folders stay as they are. Then delete the old `Install Game Files.bat`: it's no longer needed (and it's the file some antivirus programs objected to). When Windows asks about `BRRFIX.INI` and `GAMEFILES.INI`, you can keep yours: neither has changed, and they hold your settings and the note that your game's files have been checked. Let it replace everything else.

## Known issues

- Windows' SmartScreen may still warn about `Big Red Racing.exe` the first time, as it isn't signed: choose "More info", then "Run anyway".
- A few antivirus engines may still flag the launcher's programs until their makers catch up; please tell us in [Issues](https://github.com/reeshub/brrfix/issues) if yours does.

Big Red Launcher and the DOS patch are free software under the GNU General Public License, version 3 or later. *Big Red Racing* itself is not included, and remains the property of its rights holders.
