# Horizontal Jetpack

A Satisfactory mod for flying with the jetpack. Take off with **Space**, or press **Left Shift + C** in the air, for example between two slides. From then until you land:

| Keys | Movement |
|---|---|
| Space | Up |
| C | Down |
| Space + C | Hover: brake to a stop and hold that height |
| Left Shift + WASD | Sideways, relative to your view |
| Left Shift alone | Where you look |

Left Shift works together with all of the others. On its own it only pushes sideways, so you still fall. Every key fires the jetpack and burns fuel. Hovering burns a quarter of the normal amount.

You keep accelerating for as long as the jetpack fires, with no speed limit and no terminal velocity. The fuel sets the rate:

| Fuel | Acceleration |
|---|---|
| Packaged Fuel | 16 m/s² |
| Solid Biofuel, Packaged Liquid Biofuel | 20 m/s² |
| Packaged Turbofuel, Packaged Rocket Fuel | 32 m/s² |
| Packaged Ionized Fuel | 39 m/s² |

## Fall damage

What counts is how fast you hit the ground. Firing the jetpack does not make a landing safe by itself: you have to slow down with Space or by hovering, and early enough. The first 5 m/s of the landing speed are forgiven, and a drop of less than 10 m from the highest point of the flight never hurts.

The exception is a slide. Land with Left Shift + W + C held, moving sideways at 6 m/s or more and at least half as fast as you fall, and you slide out unhurt.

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

The keys are fixed: Space, C and Left Shift.

The first start writes `FactoryGame\Configs\HorizontalJetpack.ini`. `Acceleration` is in cm/s² for liquid biofuel, and the other fuels scale from it. `MaxSpeed` is in cm/s, and 0 means no limit. `VerticalAcceleration` is the climb rate, and 0 restores the game's own climb limit and terminal velocity. If your file is from an older version, add that line yourself. The game picks up changes within two seconds.

## Build

`build.ps1` needs the Satisfactory build of Unreal Engine 5.6.1 and the MSVC 14.38 tools. It does not need Wwise. See [How it works](docs/HOW-IT-WORKS.md).
