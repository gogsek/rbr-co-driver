# Co-driver for Richard Burns Rally (RSF)

**Two players, one car.** One of you drives. The other sits in the co-driver's seat in their own game, sees the drive live and reads the pacenotes over voice chat, similar to the co-driver mode in WRC Generations.

## What it does

- **Shared ride:** the co-driver's game follows the driver's car. The 3-2-1 countdown starts for both of you.
- **Pacenotes as cards:** press the button when the hand is in the green to unlock the next notes, or switch to reading only.
- **Driver's gauges:** the co-driver sees the driver's steering, pedals, gear, speed and revs. In the same car you also hear the driver's engine.
- **Four difficulties:** from easy to expert. On the higher ones a badly timed press can give you a wrong note.
- **Your own style:** corners as 1 to 9, 9 to 1, or the WRC scale. Notes from your own files, the Luppis pack or the official ones.
- **Nine languages:** English, Czech, Slovak, German, Polish, Hungarian, French, Spanish and Italian.

The two games connect directly, over your home network or a VPN such as Radmin VPN. There is no server and no account.

## Install

You need Richard Burns Rally with the RSF (Rallysimfans.hu) package. Both players need the plugin.

1. Download the zip from [Releases](../../releases).
2. Close the game and copy `Co-driver.dll` into the `Plugins` folder inside your RBR folder.
3. In the game, open **Options > Plugins > Co-driver**.

The file is not signed, so some antivirus programs may warn about it. If you prefer, you can [build it yourself](#build-it-yourself).

## Quick start

1. Choose the roles: one Driver, one Co-driver.
2. Enter the other player's IP address and choose Connect.
3. The driver starts a stage in RSF as usual.
4. The co-driver opens Practice and chooses Start Stage. The stage and the car are already selected.
5. The co-driver presses Space (A on Xbox, cross on PlayStation) to say "ready". The driver then holds the ignition for about a second and 3-2-1 starts for both.

The full manual is available in [English](docs/MANUAL-EN.txt), [Čeština](docs/MANUAL-CZ.txt), [Slovenčina](docs/MANUAL-SK.txt), [Deutsch](docs/MANUAL-DE.txt), [Polski](docs/MANUAL-PL.txt), [Magyar](docs/MANUAL-HU.txt), [Français](docs/MANUAL-FR.txt), [Español](docs/MANUAL-ES.txt) and [Italiano](docs/MANUAL-IT.txt).

## Found a bug?

1. Right after the run, open **Settings > Pack logs for a bug report** on the plugin page.
2. This creates `Co-driver-zaznamy.zip` in your `Plugins` folder. It holds the logs and your plugin settings. IP addresses are removed.
3. Send the zip with a short description of what happened, either:
   - on Discord to **gogsek**, or
   - here on GitHub: open a [new issue](../../issues/new) and drag the zip into it.

Please do this before your next run, because the logs get overwritten.

## Made with AI

The code was written by AI (Claude). Neither of us knows C++, the language this plugin is written in. We are two friends who just wanted to have fun and ride together in RBR. The ideas and the testing in the game are ours.

So please be patient with us. If you do know C++ and spot something wrong, we will be glad if you tell us.

## Help with translations

No native speakers have checked the translations and manuals yet. To fix one:

1. Take the file of your language from the [translations](translations) folder.
2. On each line change only the part after the second `|`. Keep marks such as `%d` and `%s`.
3. Put the file next to `Co-driver.dll` and restart the game to see it.
4. Send it to us on Discord or in an [issue](../../issues/new).

## Build it yourself

You need Visual Studio 2022 or its Build Tools, with C++ for x86. Run `build.bat` and it creates `Co-driver.dll`. The comments in the source are in Czech.

## Note

This is an unofficial fan project. It is not made or endorsed by the RSF team or by the makers of Richard Burns Rally.
