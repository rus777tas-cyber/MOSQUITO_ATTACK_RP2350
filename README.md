# MOSQUITO_ATTACK_RP2350

MOSQUITO_ATTACK native game module for Waveshare RP2350-PiZero and GAME_ENGINE_RP2350.

## Game rules

- Default round duration: 240 seconds; configurable from 60 to 1800 seconds.
- Default ticket divider: 5; configurable from 1 to 100.
- Final ticket quantity is `max(0, kills - attacks) / ticket_divider`, using integer division.
- The game owns its gameplay rules, score, rendering, and game-specific settings.

## Settings and microSD persistence

The existing launcher path **SETUP → GAME SETTINGS** forwards the settings event to this active game.
MOSQUITO_ATTACK owns its settings UI and stores its configuration separately:

- `0:/GAMES/MOSQUITO_ATTACK.ini`
- Settings include round duration, ticket divider, motor polarity, sensor polarity, and audio preferences.
- The file writer verifies the temporary file and readback, then uses a backup/restore path.

The engine does not store MOSQUITO_ATTACK-specific settings.

## Shared ticket dispenser

The physical dispenser is owned by GAME_ENGINE_RP2350. This module does not compile a private
GPIO ticket driver. It requests payout through the shared engine service and supplies its
game-specific motor/sensor polarity settings.

- ENABLE: GP14
- PULSE: GP15
- CONTINUE: GP5

The engine services pulse counting, timeout/fault state, motor stop, CONTINUE resume, and
payout completion. The game reports completion through its NativeGameApi adapter.

## CMake integration

The parent project initializes the Pico SDK, DVI, FatFs, and GAME_ENGINE platform APIs, then
adds this repository with `GAME_ENGINE_ROOT` pointing at the engine checkout. The module
exports the `mosquito_attack_rp2350` and `mosquito_attack_rp2350_usb_host` static targets.

The module is maintained separately from GAME_ENGINE_RP2350. Its source is pinned by commit SHA
in the engine's FetchContent declaration so firmware builds remain reproducible.

## microSD package layout

```text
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

The GPKG profile is `native_builtin`: the package contains graphics/audio assets and metadata,
while game logic is native code linked into firmware. The bytecode compatibility area is not
arbitrary executable game logic.

Full RP2350 firmware compilation and physical dispenser validation remain separate verification steps.
