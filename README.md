# Horizontal Jetpack

A Satisfactory mod. Hold **Left Shift** while the jetpack is firing and it pushes you along WASD. With no movement key held, it pushes where you look.

You keep accelerating for as long as the jetpack fires. The fuel sets the rate.

Hold **Space** without Shift and you keep accelerating upwards at the same rate, with no climb limit. Falling with a jetpack on has no terminal velocity either. Hold **C** as well as Space to thrust down instead of up.

Firing the jetpack resets the fall: only the speed gained since it last fired counts for fall damage. Diving with C does not reset it, so a dive into the ground hurts. Land with C held while moving forward at 6 m/s or more and you slide out of the dive unhurt. While Shift is held the game's normal climb applies, so you can fly level.

| Fuel | Acceleration |
|---|---|
| Packaged Fuel | 16 m/s² |
| Solid Biofuel, Packaged Liquid Biofuel | 20 m/s² |
| Packaged Turbofuel, Packaged Rocket Fuel | 32 m/s² |
| Packaged Ionized Fuel | 39 m/s² |

## Install

Windows, Steam version of the game, build 520140 or newer.

1. Close Satisfactory.
2. In Steam, right-click Satisfactory, then Manage, then Browse local files. Open the `FactoryGame` folder and create a folder named `Mods` in it if there is none.
3. Install [Satisfactory Mod Loader 3.12.1](https://github.com/satisfactorymodding/SatisfactoryModLoader/releases/tag/v3.12.1): download `SML-Windows.zip` and unpack it into `Mods\SML`, so that `Mods\SML\SML.uplugin` exists. Skip this if you already have it.
4. Download `HorizontalJetpack.zip` from the [latest release](https://github.com/watchthelight/HorizontalJetpack/releases/latest) and unpack it into `Mods`, so that `Mods\HorizontalJetpack\HorizontalJetpack.uplugin` exists.
5. Start the game.

## Multiplayer

The host and every player who wants the thrust need the mod, version 1.2.0 or newer. Players without it can still join. Joined-player support is new in 1.2.0 and has not been tried in a real session yet.

## Settings

The first start writes `FactoryGame\Configs\HorizontalJetpack.ini`. `Acceleration` is in cm/s² for liquid biofuel, and the other fuels scale from it. `MaxSpeed` is in cm/s, and 0 means no limit. `VerticalAcceleration` is the climb rate, and 0 restores the game's own climb limit and terminal velocity. If your file is from an older version, add that line yourself. The game picks up changes within two seconds.

## Build

`build.ps1` needs the Satisfactory build of Unreal Engine 5.6.1 and the MSVC 14.38 tools. It does not need Wwise. See [How it works](docs/HOW-IT-WORKS.md).
