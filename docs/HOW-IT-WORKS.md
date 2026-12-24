# How it works

All code is in `plugin/Source/HorizontalJetpack/Private/HorizontalJetpackModule.cpp`.

## Each frame

1. The mod finds the local player and checks for an equipped jetpack. Flying starts when the jetpack fires, or with Left Shift and C in the air, and ends on landing. Left Shift alone does not start it, because it is also the sprint key.
2. If the player is flying and holds C or Left Shift without Space, the mod presses the input action the jetpack listens to, through Unreal's Enhanced Input. The game then burns fuel, shows the flames and tells the other players, as it does for a real key.
3. While the jetpack fires and Left Shift is held, the mod adds `direction * acceleration * frame time` to the horizontal velocity. The direction is the movement input relative to the view. Shift without WASD uses the camera's heading.
4. The keys decide the vertical speed, described below.

## Vertical movement

The game adds its own lift while the jetpack fires and damps fast climbs. The mod replaces that: it continues from the vertical speed it set on the last frame. If the real speed is far off, the player hit something, and it starts again from the real speed.

- Space adds the fuel's acceleration upwards, C downwards.
- Space and C together brake to a stop and then hold that height.
- Left Shift alone leaves only gravity.

The engine clamps falling at the physics volume's terminal velocity. The mod raises that limit while the local player is airborne with a jetpack and puts it back afterwards. The limit belongs to the area, so anything else falling there is unclamped too.

## Fall damage

The game reads fall damage from a curve, using the landing speed. Once a player has fired the jetpack, the mod swaps in a flat curve until they land. Its value is the game's own damage for the speed gained since the jetpack last fired.

Firing with C held is a dive and does not reset the fall. If the player dived, still holds crouch and moves sideways at 6 m/s or more and at least half as fast as they fall, the value is zero, because the landing should turn into a slide. The game takes the damage before the slide starts, so this is a prediction. The log says whether the slide happened.

## Fuel

Each fuel has a thrust power in the game's data (`mThrustPower`). The mod divides it by 5000, the value for liquid biofuel, and multiplies the configured acceleration by the result.

## Cheaper hovering

The game takes fuel out of `mCurrentFuel` every frame, on the host only. While a player hovers, the host puts three quarters of the last frame's burn back. It cannot see a joined player's keys, so for them it counts firing at a steady height as hovering.

## Reading the jetpack

The mod does not link to the game's own module. It looks up the fields `mActiveEquipments`, `mIsThrusting`, `mCurrentFuelType` and `mAllowedFuelTypes` by name through Unreal's reflection. If a game update renames one, the mod writes an error to the log.

This is also why the build works without Wwise. `project/` is a small Unreal project whose target is named `FactoryGameSteam`, so the DLL links to the same engine libraries the game ships.

## Multiplayer

A joined player's game does the push itself. The host simulates every player too, knows nothing of that push and would pull the player back. So the host accepts a joined player's own position while they are airborne with a jetpack, and for one second after they land. After that the normal checks return.
