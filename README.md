# PCSX2

![Windows Build Status](https://img.shields.io/github/actions/workflow/status/PCSX2/pcsx2/windows_build_matrix.yml?label=%F0%9F%96%A5%EF%B8%8F%20Windows%20Builds)
![Linux Build Status](https://img.shields.io/github/actions/workflow/status/PCSX2/pcsx2/linux_build_matrix.yml?label=%F0%9F%90%A7%20Linux%20Builds)
![MacOS Build Status](https://img.shields.io/github/actions/workflow/status/PCSX2/pcsx2/macos_build_matrix.yml?label=%F0%9F%8D%8E%20MacOS%20Builds)
[![Codacy Badge](https://app.codacy.com/project/badge/Grade/1f7c0d75fec74d6daa6adb084e5b4f71)](https://app.codacy.com/gh/PCSX2/pcsx2/dashboard?utm_source=github.com&utm_medium=referral&utm_content=PCSX2/pcsx2&utm_campaign=Badge_Grade)
[![Discord Server](https://img.shields.io/discord/309643527816609793?color=%235CA8FA&label=PCSX2%20Discord&logo=discord&logoColor=white)](https://discord.com/invite/TCz3t9k)

PCSX2 is a free and open-source PlayStation 2 (PS2) emulator. Its purpose is to emulate the PS2's hardware, using a combination of MIPS CPU [Interpreters](<https://en.wikipedia.org/wiki/Interpreter_(computing)>), [Recompilers](https://en.wikipedia.org/wiki/Dynamic_recompilation) and a [Virtual Machine](https://en.wikipedia.org/wiki/Virtual_machine) which manages hardware states and PS2 system memory. This allows you to play PS2 games on your PC, with many additional features and benefits.

## About This Copy

This is a personal copy of PCSX2 with extra features. It isn't made or supported by the PCSX2 team, so please don't report its problems to them. The code of these features was written with the help of an LLM, and is not meant to be sent to the official project.

- **Quick menu:** a small menu with save states, graphics, picture, sound, speed, cheats and achievements. Set "Open Quick Menu" under Settings > Hotkeys. It reopens where it was left until the game is closed or changed. Its graphics and picture settings are saved for each game.
- **Save states:** 999 slots with screenshots. A game starts on its latest one, and all of its slots can be emptied at once.
- **Picture effects:** Bloom, Vibrance, Vignette and Tone Mapping, next to PCSX2's own brightness, contrast and saturation.
- **Hotkeys:** combinations don't reach the game, there is an optional button to hold, and new ones are confirmed with a button. "Use Controller Layout" sets up a whole controller.
- **Controller profiles:** a profile can be chosen automatically by the controller which is connected.
- **Cheats:** load a `.pnach` file directly, next to the current cheats or instead of them. Turn cheats on and off while playing, mark favorites, change their order, hide or remove them.
- **Achievements:** any `.wav` or `.mp3` file as a sound, a separate look and sound for completing a set, size and opacity, and previews. "Export Achievement Rules" in the quick menu, or in the achievement settings, saves what each achievement of the running game checks to `achievement rules` in the PCSX2 folder in Documents.
- **Updates:** Help > Check for Updates installs the newest release of this copy. Help > Check Official PCSX2 only tells what's new in the official one.

## Project Details

PCSX2 has been in development for more than 20 years. Past versions could only run a few public domain game demos, but newer versions can run most games at full speed, including popular titles such as Final Fantasy X and Devil May Cry 3. Visit the [PCSX2 compatibility list](https://pcsx2.net/compat/) to check the latest compatibility status of games (with more than 2500 titles tested).

Installers and binaries for both stable and nightly builds are available from [our website](https://pcsx2.net/downloads/).

## System Requirements

PCSX2 supports Windows, Linux, and Mac platforms. Our [setup documentation page](https://pcsx2.net/docs/setup/requirements) contains additional details on software and hardware requirements.

Please note that a BIOS dump from a legitimately-owned PS2 console is required to use the emulator. For more information, visit [this page](https://pcsx2.net/docs/setup/bios/).

## Contributing / Building

PCSX2 supports translation into other languages using [Crowdin](https://crowdin.com/project/pcsx2-emulator).

See the [Contribution Guide](https://pcsx2.net/docs/contributing/) for more info on how to contribute.
