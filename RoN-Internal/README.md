# Notes on the tool

Here's the core implementation of the internal trainer.

## Architecture

*   **`Main.cpp`**: Handles the main logic thread, input handling, and the hooking loop.
*   **`Hooks.cpp`**: `AHUD::ReceiveDrawHUD` VTable hook implementation.
*   **`GameData.cpp`**: Finds the entities and works out what they are. Runs on the game thread, because it calls game functions on them.
*   **`Visual.cpp`**: Draws the outlines, names and counter.
*   **`Renderer.cpp`**: Drawing helpers. They use the game's canvas, or the overlay when it's on.
*   **`Overlay.cpp`**: The optional overlay window.
*   **`SdkCheck.cpp`**: Checks that the SDK fits the running game.
*   **`Dump.cpp`**: Writes everything the tool sees to the console and log.
*   **`OfficialScore.cpp`**: Memory patching logic to bypass game mod detection.

## Implementation Details

### 1. VTable and hooking

**Why:** VTables in C++ are static per class. Hooking `ReceiveDrawHUD` on one `AHUD` instance modifies the VTable for *all* instances.  
**How:**
*   We hook the current `AHUD` instance found in `UWorld`.
*   **Important note:** On level transition, the old `AHUD` is destroyed but the VTable stays, so a new HUD of the same class is already hooked. We only restore the original pointer (`Hooks::Reset`) when a different HUD class shows up, for example going from the menu to a mission, or when unloading.
*   Before unloading, we wait until the game has left our hook. If it never does, the DLL stays loaded but unhooked.

### 2. SEH & C++ Unwinding

**Why:**  I decided to use Structured Exception Handling to catch access violations without crashing the process. An entity can disappear while we are looking at it, and then we only want to skip that one.  
**How:**
*   SEH doesn't like C++ object unwinding.
*   So each `__try` sits in a small function of its own, like `SafeLoopBody` or `TryDrawEntity`, which calls the function that does the work.

### 3. Official Score Patching

**Why:** The game flags sessions as "Modded" with a few different checks, which leads to "Unofficial scoring".  
**How:** We patch four specific boolean flags:
1.  `AScoringManager::bIsOfficialScoring`
2.  `AReadyOrNotPlayerController::bClientModded`
3.  `UCommanderProfile::bIsModded`
4.  `UReadyOrNotGameInstance::ModdedLevelDataAssets`

### 4. Drawing

**Why:** `UCanvas` functions and most functions on game objects are only safe to call from the game thread.  
**How:** `ReceiveDrawHUD` runs there every frame, so both the entity list and the drawing happen inside that hook. The list is refreshed at most every 50 ms.

*   **Skeletons:** `DiscoverRig` finds the bones by name, and we draw lines between their positions from `GetSocketLocation`. Lines longer than 75 cm are skipped, because a head or limb that got shot off can end up anywhere.
*   **Behind walls:** The game stops updating bones it isn't rendering, so we set `VisibilityBasedAnimTickOption` to `AlwaysTickPoseAndRefreshBones` to keep skeletons moving.
*   **Boxes on bodies:** These come from the bones, since the actor stays where it was when the body falls.

### 5. Overlay

**Why:** Outlines drawn on the game's canvas always show up in recordings.  
**How:** `Overlay.cpp` draws the same shapes with Direct2D in a click-through window over the game, and `SetWindowDisplayAffinity` leaves it out of screen captures. The game works out a frame before it reaches the screen, so the shapes wait `SyncFrames` frames to line up with it.

## Keys
*   **F1**: Outlines on/off
*   **F2**: Skeletons on/off
*   **F3**: Only show boxes and names for living suspects
*   **F4**: What's left counter on/off
*   **F5**: Reload `RoN-Internal.ini`
*   **F6**: Official score patch on/off. This one can crash the game.
*   **F7**: Boxes on/off. Names, skeletons and trap outlines stay.
*   **F9**: Dump entities to the console and log, and how much time the tool takes per frame
*   **Page Up / Page Down**: Move the overlay later or earlier until it lines up with the picture
*   **End**: Unload the DLL

## SDK
The `SDK/` folder contains a shortened version of the [Dumper-7](https://github.com/Encryqed/Dumper-7) output. Only headers required for compilation are included in the repository. If the game updates and the trainer doesn't work, it's probably due to new offsets. Use Dumper-7 to get new offsets.

After dumping, run `update-sdk.ps1` in the main folder. It takes the files the project needs from the newest dump in `C:\Dumper-7` and rebuilds the DLL. If that fails, it puts the old SDK back.
