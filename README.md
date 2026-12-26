# MOSQUITO_ATTACK — RP2350 Game Engine port

This directory is the first isolated source snapshot of the **working M4.8.1 RP2350 game module**. It was copied from:

- Repository: `rus777tas-cyber/GAME_ENGINE_RP2350`
- Branch: `feature/universal-game-shell`
- Snapshot commit: `487f4d7c540eec2877b622fcb6712f80b4241902`

The snapshot is deliberately kept under `port/game_engine_rp2350/`; the legacy standalone RP2040 firmware at the repository root is not overwritten.

## Contents

`src/` contains the game logic, renderer, game-specific settings UI, audio mixer/streaming, ticket dispenser, and the native game adapter:

- `game.c/.h`, sprite/background headers — gameplay and scanline rendering.
- `audio.cpp/.h`, `audio_files.cpp/.h`, `audio_stub.c` — game audio, WAV loading and streaming.
- `ticket_dispenser.c/.h` — GP14 enable, GP15 pulse input, GP5 continue.
- `mosquito_setup.cpp/.h` — game-specific settings, kept separate from system SETUP.
- `native_game.cpp` — adapter implementing the engine's `NativeGameApi`.

## CMake integration target

A first integration target is provided in `port/game_engine_rp2350/CMakeLists.txt`. It builds the extracted files as `mosquito_attack_rp2350` and expects the parent build to have initialized the Pico SDK and `pico-fatfs-sd`, with `GAME_ENGINE_ROOT` pointing at the engine checkout. This target has been authored but has **not yet been compiled**; include/link details must be validated in the engine build before switching firmware over to it.

## Important integration status

This is a **source extraction stage**, not yet a standalone build or a runnable independent package. The adapter intentionally consumes engine-owned interfaces:

- `game_engine/native_game.h`, `game_engine/gpak.h`, `game_engine/audio.h`;
- FatFs (`ff.h`) and Pico SDK GPIO/critical-section/runtime APIs;
- the engine's RP2350 audio output and DVI scanline renderer.

The engine branch still contains its known-good copy. No game sources have been removed from the engine and no stable branch was changed.

## Existing microSD compatibility

The existing card layout remains the target:

```
GAMES/
  MOSQUITO_ATTACK/
    game.gpkg
    audio/
      music.wav
      fly.wav
      approach.wav
      attack.wav
  MOSQUITO_ATTACK.ini
  GAME_ENGINE_AUDIO.ini
  GAME_ENGINE_CREDITS0.DAT
  GAME_ENGINE_CREDITS1.DAT
```

The current GPKG profile is `native_builtin`: the package contains graphics/audio assets and metadata, while game logic is native code linked into firmware. The 12-byte bytecode area is a HALT compatibility stub; it is **not** executable game logic. This extraction preserves that behavior and does not claim arbitrary GPKG code can already run dynamically from microSD.

## Next integration work

1. Define and freeze the engine/game boundary around `NativeGameApi` and the per-game settings callbacks.
2. Build this extracted module as a separate CMake target/library against engine-provided interfaces.
3. Point the engine at the extracted module without changing its runtime behavior.
4. Verify both firmware targets and regression tests; then remove the duplicate game sources from the engine in a separate, reviewed change.
5. Keep the existing GPKG and SD-card layout backward compatible. A future portable bytecode profile is a separate project.

Do not treat this snapshot as hardware-validated independently. The source it was copied from is part of the user's hardware-validated M4.8.1/universal-shell firmware.
