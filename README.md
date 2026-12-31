# CLANS Open Edition

An Unreal Engine 5.9 C++ technical prototype derived from CLANS. The staged edition uses an original, compact movement and collision test level built from built-in engine primitives, four original constant materials, and a placeholder avatar. This is not the full commercial game.

## Getting started

Install Unreal Engine 5.9 separately under Epic's terms and the supported Windows C++ build tools. Open ClansGAME.uproject and build the ClansGAMEEditor target. Open /Game/CLANS/Maps/L_OpenEdition and press Play. WASD and mouse control the native character.

For command-line launch on Windows, set UE_ROOT to your local Unreal Engine 5.9 installation path, then run RunOpenEdition.cmd. The map is included. To recreate it in an empty Content folder, run Scripts/generate_map.py, Scripts/fix_lighting.py, and Scripts/polish_map.py using separate editor launches with -ExecutePythonScript. The first script refuses to overwrite an existing map.

## Validation

The editor target compiled successfully. The native game loaded L_OpenEdition with ClansGameMode and produced an actual 1280x720 screenshot during a 15-second smoke run, which exited successfully. This confirms startup, not comprehensive gameplay, network, portability, or visual quality.

## Scope and license

No original commercially licensed content packs, city assets, MetaHuman, original game map, engine binaries, compiled build, or original repository history are included. Unreal Engine is a separate dependency. See https://www.unrealengine.com/eula/unrealengine and https://www.fab.com/eula.

The original code and documentation of this edition are available under the MIT license (see LICENSE). The original example map and four materials are provided to run and study the demo. This does not grant rights to the separate commercial CLANS project, Unreal Engine or third-party assets. This is an early prototype; external usage and adoption have not been established.


