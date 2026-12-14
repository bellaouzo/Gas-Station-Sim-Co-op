# Player looks: colours and characters

> **Status:** syncing (colours, characters and the top tint; untested in game).
> **Sources:** headers `GSS2.hpp` and `Engine.hpp` (build 22000268, `research/dumps/build-22000268-full/CXXHeaderDump/`); the puppet character Blueprints, their skeletal meshes and material instances, and the `MM_Props` and `Fabric_Master` materials with their compiled shader maps, exported with AssetExport. No trace: nothing in the game changes these at run time.
> **Needed by:** the "Player customization / colours" card.

## Summary

Each player picks a colour and a character in `GSSCoop.ini` (`[Player] Colour` and `Character`), the main menu's **Co-op look** screen or the Co-op tab. The colour marks the player on the name tags, the player list and the top of their character on the other machines; the character is the body the others see. Both go through the host, so joiners get everyone's, and a change mid-session shows at once. The base game has no player customisation of its own: the local player is first person and other players are mod puppets (`game/players/PuppetManager`). A puppet whose player drives Rudy is hidden in its driver's seat, and one whose player rides along stands on the vehicle (`vehicles.md`, "Riding along").

## Characters

Puppets are characters spawned without AI. They must be a class the AI manager never spawns, or a player could be taken for a customer (`PuppetLooks`). The four candidates are the only ones offered (`core::k_bodies`):

| Choice | Class | Body meshes | Top: component, slot, material (master) |
|---|---|---|---|
| Hoodie, "Man in a hoodie" | `Customer_ma_Hoodie01_v01_C` | `ma_Hoodie01_v01_SK` | `UpperBody_SMC` 0, `ma_Hoodie01_v03` (`MM_Props`) |
| Tshirt, "Woman in a T-shirt" | `Customer_fe_Tshirt02_v01_C` | `fe_Tshirt02_v01_SK` (slot 1 skin) | `UpperBody_SMC` 0, `fe_Tshirt02_v01` (`MM_Props`) |
| Party, "Party guy" | `AIHuman_NBM_Male_BP_C` | `LowerBody_SMC` `SK_Ma_BusParty_10` (whole outfit), `UpperBody_SMC` `SK_Ma_Alien_Mask_01` | `LowerBody_SMC` 3, `ma_New_Party_guy_v10` (`MM_Props`) |
| Top, "Woman in a top" | `AIHuman_NBM_Female_BP_C` | `SK_Fe_T_09` (slot 0 skin) | `UpperBody_SMC` 1, `19I20Topv3` (`Fabric_Master`) |

The fallbacks used only when none of these load, `Customer_NBM_Ma_30_C` and `Customer_NBM_FE_12_C`, are tinted too (`UpperBody_SMC` slot 1, and slots 0 and 1). All of them derive from `AIHumanBase_BP_C : AAICharacterBase`, whose `UpperBody_SMC` (0x528) and `LowerBody_SMC` (0x530) are plain skeletal mesh components; `CharacterMesh0` is the invisible base body the animations drive. Before choices existed every player already got one of these four by id, so the body animations, gestures, seated poses and tool poses all work on each (they pick by skeleton). Other customer classes (`Customer_NBM_FE_01..60`, `Customer_NBM_Ma_01..39`) are NPC spawns and are not offered. A chosen character that doesn't load, or that the AI manager does spawn on this build, falls back to the one picked by id with a warning in the log.

Changing character destroys the puppet and spawns the new class at once. Held tools, pallets and gestures already follow a new puppet actor, as after a map change.

## Tinting the top

None of these Blueprints change their materials at run time (no `CreateDynamicMaterialInstance`, `SetMaterial` or `SetVectorParameterValue` in their bytecode, and no outfit or colour fields on `AAICharacterBase`). The material instances are shared by every customer of that model, so the mod never writes to them. `PuppetTint` calls `UPrimitiveComponent::CreateDynamicMaterialInstance(slot)` on the puppet's own component (a second call returns the same instance) and sets parameters on that:

- **`MM_Props`** compiles one colour parameter, `AlbedoHue` (default white, so a multiplier over `AlbedoTexture`). These tops' albedos are already coloured, so the mod also sets `AlbedoTexture` to the material's own default `Grey_C` (mid grey, 129) when it is loaded, and scales the hue by 1 / 0.22 so the top shows the colour itself. The normal map keeps the folds.
- **`Fabric_Master`** with its "Use tint masks" switch on compiles `mask1`, `mask2` and `mask3`, which colour the R, G and B regions of the `mask1` texture over a greyscale albedo. All three get the colour, so the blend order doesn't matter.

A parameter the material doesn't compile is ignored by the engine. Colours are sent as palette indexes and turned into linear colour for the material.

## Protocol

| Message | Dir | Channel | Fields |
|---|---|---|---|
| `StyleChoice` (19) | client to host | reliable | `colour` u8, `body` u8 (0 = Auto) |
| `PlayerStyles` (24) | host to all | reliable | list of `{id, colour, body}`; colour never Auto |

A client sends its choice when the session starts and whenever the setting changes. The host keeps every player's choice (`core::StyleBook`), settles the Auto colours (each Auto player, in id order, gets the first colour from its default by id that nobody else has; chosen colours are kept, so two players only share one if both picked it) and sends the whole list whenever it changes, which includes every join and leave. Until a list arrives the HUD uses the colour by id, which matches the old fixed palette.

## Open questions

- `AlbedoHue` as a plain multiplier is inferred from its white default; the pixel shader isn't in the package. If the Hoodie, Tshirt or Party tops come out too bright or too dark in game, lower or raise the 1 / 0.22 scale.
- The Party guy wears an alien party mask by default (`UpperBody_SMC`); it is left as is.
