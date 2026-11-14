# Temporary sprint and first-person motion trial

Baseline pushed on main: cdbfbd0d94122a3d8fac4d7feb97378f0c454294. Local complete runtime backup is recorded in out/weapon-research/pre-sprint-camera-backup.txt.

Hold Left Shift while moving forward to sprint at up to 5.8 m/s. Forward diagonals share the same resultant speed. No sprint from rest, backwards, strafing, crouching, aiming, swimming or airborne movement. The ground filter retains its existing action exclusions. This trial has no AP drain. Left Shift also has Fallout's native walk/run binding; the sprint target compensates while forward movement is eligible, and other movement retains that binding.

First-person motion trial uses the existing camera adapter: 2 cm vertical bob, 0.8 cm sway, 0.45 degree roll. It is NOT Enhanced Camera and does not add a visible body. The Enhanced Camera official Nexus download could not be obtained automatically. Toggle first-person normally using the game's view key.

Disable individually in Data/FOSE/Plugins/FalloutMesquidaMotion.ini using Sprint Enabled=0 or View Enabled=0, then restart. To fully restore the installed checkpoint, exit the game and run scripts/restore-sprint-camera-trial.ps1. It restores only the two changed installed files and status record. Source remains on the experiment branch.

Validation: movement/sprint direction, no idle injection, diagonal speed cap, release, and crouch exclusion checks; build passed. Live sprint speed and camera feel remain user playtest items.
