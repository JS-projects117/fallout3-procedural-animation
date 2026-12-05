# Game-only diagnostic control

This optional test interface accepts a fixed list of commands from a local per-process mailbox. It does not emit Windows input, move the mouse, change foreground windows, open the console UI, launch the game, save, teleport, or execute arbitrary caller-provided scripts.

Enable `TestControl=1` in the local `FalloutMesquidaMotion.ini` Diagnostics section before starting Fallout manually. Distribution default is off. The client is `tools/fallout_test_control.py`:

```
python tools/fallout_test_control.py status --pid GAME_PID
python tools/fallout_test_control.py load_test_save --pid GAME_PID
python tools/fallout_menu_probe.py --pid GAME_PID
python tools/fallout_test_control.py ack_test_notice --pid GAME_PID
python tools/fallout_test_control.py move_forward --pid GAME_PID --duration 1
python tools/fallout_test_control.py stop --pid GAME_PID
python tools/fallout_test_control.py startup --pid GAME_PID
```

The startup sequence waits two seconds between one-second movements in four directions. Actual speed comes from the game's native movement settings, not forced actor translation. Movement requests have a five-second limit; new requests older than two seconds are rejected. Menus and invalid player state stop movement requests. Eight verified native directional query callsites consume a bounded test direction; no DirectInput or FOSE tap queue is used. Expired requests immediately return to native controls. The interface never changes focus. Background execution must be verified by increasing synthetic_queries and actual movement telemetry; acknowledgement alone is not enough. Gamepad input mode can bypass the hooked keyboard queries.

Commands use `v1 ID OP SPEED DURATION` in `%LOCALAPPDATA%/FalloutProceduralAnimation/control-PID/command.txt`; SPEED must be zero for native speed. The client publishes atomically and reads matching acknowledgements from `status.json`. Success acknowledges dispatch/completion, not visual animation quality. `player-start-PID.jsonl` provides native/helper/final foot positions around movement onset when StartupCapture is enabled.

Initial scope is main-menu status, loading the fixed FPA_TestCheckpoint save, player directional movement, and stop. The save-load command is restricted to the main menu with no loaded player scene; arbitrary save names and script text are not accepted. Weapon changes, jumping and NPC navigation require further verified engine integration. Native engine addresses are gated to the supported Fallout 3 executable. The game must already be running and processing input. No tests run automatically on installation.

## Cursor availability on test launches
The launcher sets Fallout.ini Controls/bBackground Mouse=1 before starting the game, with a backup. In the supported executable this chooses DirectInput foreground/nonexclusive mouse mode instead of foreground/exclusive mode. Windowed mode is retained. No cursor movement, window focus command, or desktop input is sent.

Test launches also set General/bAlwaysActive=1 so the menu command loop can continue while unfocused. This changes simulation/update behavior, not mouse or keyboard cooperative acquisition. The bounded diagnostic movement override does not require physical keyboard acquisition; the tool does not bring the game to the foreground.

## Informational notices
The read-only menu probe extracts bounded native message text, visible menu IDs and launch-mode flags without screenshots. `ack_test_notice` only acknowledges the exact observed English Point Lookout introduction or Fast Travel tutorial, with one OK button, matching native callback and warning context. It uses the normal game button handler and rejects other dialogs. It never accepts purchases, save overwrites, quit confirmations or arbitrary menu choices.

## Live validation (December 5, 2026)
Main-menu fixed-save load, four bounded directional starts, stop and the exact Point Lookout OK acknowledgment completed in PID 19188. Native query counters increased on all four movements. Captured final feet first exceeded 5 cm excursion 203/219/125/141 ms after the acknowledged forward/backward/left/right request; helper age stayed within 32 ms. These are telemetry thresholds, not visual acceptance. This run did not reproduce a 1-2 second stall and does not establish NPC slope behavior. Fallout was foreground during this run; background execution remains unverified.
