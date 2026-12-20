# VI - Damage Received Modifier

A ViceHook plugin for GTA VI PC ports that increases difficulty by increasing received damage.

The default settings are intended to make the game significantly harder while still being fair. Expect to die. If it's too hard, adjust the settings outlined below.

Each hit adds extra damage equal to a configurable percent of the vanilla hit damage:

- 0% is the vanilla received hit damage
- 100% makes received hit damage double
- 200% makes received hit damage triple

Some health changes are exempt, such as from certain scripted moments in missions or from drug use. Unexpected behavior can still occur.

## Requirements

- [ViceHook](https://github.com/0x000NULL/vicehook/) 0.28.1 or newer (not included)

## Install

Copy `DamageReceivedModifier.asi` and `DamageReceivedModifier.ini` into the mods folder with `ViceHook.dll`.

Install the `.asi` and `.ini` from the same download. To uninstall, delete both.

## Settings

Edit `DamageReceivedModifier.ini`.

| Setting | Default | Description |
|---|---|---|
| `GunshotPercent` | 200 | Bullet damage. |
| `MeleePercent` | 50 | Damage from fists, melee weapons, and animals. |
| `VehiclePercent` | 100 | Damage from vehicle crashes. |
| `ExplosionPercent` | 100 | Damage from explosions. |
| `FirePercent` | 50 | Damage from burning. |
| `FallPercent` | 100 | Damage from falling. |
| `ArmorPercent` | 200 | Damage to body armor. |
| `Enabled` | 1 | 1 = on, 0 = off |
| `ModDamageLethal` | 1 | 1 = Mod damage can be lethal, 0 = Mod damage never takes you below 1 HP |
| `ToggleKey` | 33 | Mod on/off (Page Up) |
| `ModDamageLethalKey` | 34 | Lethal on/off (Page Down) |
| `Log` | 0 | 1 = log every hit and death |
| `LogSources` | 0 | 1 = log raw damage signals |

## Unexpected behavior?

If something misbehaves, such as a story mission, try disabling mod lethal damage by pressing **Page Down**. If it still misbehaves, disable the mod completely by pressing **Page Up**. When ready, press **Page Up** again to re-enable the mod.

## Reporting Problems

Set `Log=1` and `LogSources=1`, reproduce it, and send `ViceHook.log` (The log is created beside `ViceHook.dll`).

## License

MIT, see `LICENSE`. Built with the [ViceHook](https://github.com/0x000NULL/vicehook) SDK (MIT) and the ScriptHook VI NativeDB (CC BY 4.0). See `NOTICE.md`.

Not affiliated with Rockstar Games or Take-Two.
