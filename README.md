# About this fork

This is a fork I made to experiment and learn with more features and bug fixes.

**Added**
- Skeleton outlines
- A counter for what's left to do in the mission
- Names on dropped guns, evidence and traps, and labels for who to arrest or report
- Darker colors for anything behind a wall
- An overlay that stays out of screen recordings
- A check that the SDK matches your game version

**Fixed**
- Outlines going missing, sometimes for a whole mission
- Dropped guns and injured civilians not showing up
- Boxes disappearing up close or sitting in the wrong place on bodies
- Typos in the ini crashing the game
- Unloading, which is now on End because F11 also toggles fullscreen

# RoN-Internal

A simple internal tool for *Ready or Not*. This project is developed for **educational purposes only**

[RoN-Internal console](assets/Internal-console.png)  
[RoN-Internal in game](assets/ingame.png)  

## Why?

I've been interested in how "game cheats" work so I decided to create an internal tool to find out. Ready or Not seemed like a great choice as it's a game I enjoy and I didn't find anyone making one for the 1.0 update. Here's what I built.

## Technical Overview
- **Architecture:** Internal DLL (x64) using VTable hooking.
- **Hooking:** Intercepts `AHUD::ReceiveDrawHUD` that allows rendering on the game's `UCanvas`.
- **SDK:** SDK generated with [Dumper-7](https://github.com/Encryqed/Dumper-7)

## Features
- **Outlines:** Skeletons and optional 2D boxes for suspects, civilians and your team, drawn on the in-game UI so no external UI libraries like imgui needed. Traps, evidence, dropped guns and things to report get a name too, and everything turns darker when it's behind a wall.
- **What's left counter:** Lists the suspects, civilians, reports, guns and evidence you still have to deal with, and how far away the nearest ones are. It works with the outlines off, so you can play normally and only use it to find the last thing you missed.
- **Overlay:** Draws in a separate window instead of the game's UI. Windows can leave that window out of screen recordings.
- **SDK check:** Compares the SDK with the running game before hooking anything, and tells you what doesn't match.
- **Official Score Patch:** Memory patches `AScoringManager`, `AReadyOrNotPlayerController`, and `UCommanderProfile` to bypass "Modded" session flags. Level end screen might show modded playthrough but it counts as official.
- **Configuration:** INI-based settings.

## Project Structure
- `RoN-Internal/`: Primary source code and project configuration.
- `RoN-Internal/SDK/`: Minimal SDK headers and function implementations, currently for game version 1.6.1.

## How to Use
1. **Build:** Open `RoN-Internal.sln` in Visual Studio 2022 and build the solution in **Release x64** mode.
2. **Injection:** The project creates a DLL file and doesn't include an injector. You must use your own injector. The tool should open a console when it's loaded.
3. **Configuration:** Put a file called `RoN-Internal.ini` in the same directory as the DLL to change colors, keybindings and the rest. You can start from the example below. Anything you leave out uses its default.

### Example Configuration (`RoN-Internal.ini`)
```ini
[Visual]
Enabled=1
Box=0
BoxSuspectOnly=0
Skeleton=1
SkeletonHeadCircle=1
SkeletonDead=0
SkeletonDeadSuspect=1
NameTags=1
Traps=1
Evidence=1
DroppedWeapon=1
Reportable=1
BoxThickness=2.0
SkeletonThickness=1.0
Counter=1               ; "What's left" list, works with outlines off too
WallColors=1            ; Darker color when something solid is in the way
HiddenBrightness=0.35
# RGBA Floats (0.0 to 1.0)
ColorSuspect=1.00,0.00,0.00,1.00
ColorCivilian=0.00,1.00,0.00,1.00
ColorAlly=0.00,0.50,1.00,1.00
ColorSurrendered=1.00,1.00,1.00,1.00
ColorArrested=1.00,0.50,0.00,1.00
ColorTrap=1.00,0.00,1.00,1.00
ColorEvidence=0.00,1.00,1.00,1.00
ColorDroppedWeapon=1.00,1.00,0.00,1.00
ColorReportable=1.00,0.50,1.00,1.00

[Keys]
# Keybindings
ToggleVisual=112            ; F1
ToggleSkeleton=113        ; F2
ToggleBoxSuspectOnly=114  ; F3
ToggleCounter=115         ; F4
ToggleBoxes=118           ; F7
SyncMore=33               ; Page Up
SyncLess=34               ; Page Down
ReloadConfig=116          ; F5
ToggleOfficial=117        ; F6
DumpEntities=120          ; F9
Detach=35                 ; End

[Misc]
ForceOfficial=0

[Overlay]
Enabled=0          ; Draw in a separate window instead of on the game HUD
HideFromCapture=1  ; Leave that window out of screen recordings
SyncFrames=1.50    ; Hold the boxes this many frames so they line up with the picture

[Debug]
ConsoleEnabled=1
VerboseLog=0
SkipSdkCheck=0   ; 1 = run even if the SDK looks wrong for this game
```

## Credits
- [Herkkomehtala](https://github.com/Herkkomehtala/ReadyOrNot-Internal), who made the original this is forked from
- [Dumper-7](https://github.com/Encryqed/Dumper-7)
- VOID Interactive :D
