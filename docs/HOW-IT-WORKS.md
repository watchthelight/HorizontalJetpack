# How it works

All code is in `plugin/Source/HorizontalJetpack/Private/HorizontalJetpackModule.cpp`.

## Each frame

1. The mod finds the local player and stops unless they are in the air, Left Shift is down and an equipped jetpack is firing.
2. The direction comes from the movement component's acceleration, which is the WASD input relative to the view. If it is zero, the camera's heading is used.
3. It adds `direction * acceleration * frame time` to the horizontal velocity. Vertical velocity is left to the game.

## Climbing and falling

The game damps the climb once it passes a few metres per second. While the jetpack fires without Shift, the mod continues from the speed it set on the last frame and adds the fuel's acceleration. If the speed drops sharply, the player hit something, and it starts again from the real speed.

The engine clamps falling at the physics volume's terminal velocity. The mod raises that limit while the local player is airborne with a jetpack and puts it back afterwards. The limit belongs to the area, so anything else falling there is unclamped too.

## Fall damage

The game reads fall damage from a curve, using the landing speed. Once a player has fired the jetpack, the mod swaps in a flat curve until they land. Its value is the game's own damage for the speed gained since the jetpack last fired.

Firing with C held is a dive and does not reset the fall. If the player dived, still holds crouch and moves along the ground at 6 m/s or more, the value is zero, because the landing should turn into a slide. The game takes the damage before the slide starts, so this is a prediction. The log says whether the slide happened.

## Fuel

Each fuel has a thrust power in the game's data (`mThrustPower`). The mod divides it by 5000, the value for liquid biofuel, and multiplies the configured acceleration by the result.

## Reading the jetpack

The mod does not link to the game's own module. It looks up the fields `mActiveEquipments`, `mIsThrusting`, `mCurrentFuelType` and `mAllowedFuelTypes` by name through Unreal's reflection. If a game update renames one, the mod writes an error to the log.

This is also why the build works without Wwise. `project/` is a small Unreal project whose target is named `FactoryGameSteam`, so the DLL links to the same engine libraries the game ships.

## Multiplayer

A joined player's game does the push itself. The host simulates every player too, knows nothing of that push and would pull the player back. So the host accepts a joined player's own position while they are airborne with a jetpack, and for one second after they land. After that the normal checks return.
