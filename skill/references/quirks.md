# Field lessons (learned the hard way, UE 5.7, plugin 0.1.x)

Load this when a tool fails in a surprising way, before improvising a workaround.

## Running the MCP
- **Call `unreal-agent` tools one at a time.** Several in parallel in one turn kill the stdio server: the `A#`/`N#` ids are lost and the tools vanish from the session.
- **Plan B without MCP**: the plugin listens on `http://127.0.0.1:8766/rpc` (the URL in `endpoint.json` has no `/rpc`: add it). Header `X-Agent-Token`, token in `<Project>/Saved/ClaudeAgent/endpoint.json` (new token every editor start). Envelope: `{"cmd":"widget.tree","params":{...}}` (`cmd` + `params`; `command`/`method` give `UNKNOWN_COMMAND`). Pins are `GUID.PinName`. Unreal's bundled Python (`Engine/Binaries/ThirdParty/Python3/Win64/python.exe`) works for helpers.
- If Claude Code started the MCP for another project folder (a worktree, a copy), copy that editor's `Saved/ClaudeAgent/endpoint.json` into the folder the MCP was started with: the bridge re-reads it after a 401.
- `blueprint_variable op=modify type=` can open a modal dialog in the editor that hangs the MCP. Ask the user to close it.
- You cannot save a Blueprint while PIE is running ("SaveLoadedAsset failed"). Before killing `UnrealEditor.exe`, check the window title: `Preview [NetMode: ...]` means the user is playing. Ask first.

## Nodes the bridge cannot create directly
- `K2Node_GetSubsystem`: use `function_call` `SubsystemBlueprintLibrary.GetGameInstanceSubsystem` with pin `Class=/Script/<Module>.<Subsystem>` + a pure `cast`.
- Async nodes (online sessions etc.) and `K2Node_AddDelegate` (Bind Event → comes out "Bind Event to None"): clone an existing one with `clone_nodes` and rewire, or use a different design.
- `raw` + `K2Node_MakeArray` works (pins `[0]`, `Array`). `raw` ignores `properties`: for non-pin node properties (an anim node's sequence) use `plugin_raw` → `graph.set_property {"node":GUID,"properties":{"Node.Sequence":"/Game/...X.X"}}`.
- AnimGraph: `raw` with `AnimGraphNode_SequencePlayer` / `AnimGraphNode_BlendListByBool` works (`BlendPose_0` = True, `BlendPose_1` = False).
- Blackboards and Behavior Trees are not editable by the bridge: a human builds them; Claude can review them from a T3D/text export.

## Silent failures to check for
- A `variable_get` of a freshly added widget (or of the Blueprint's own variable in an ABP) comes out with a loose `self` pin → "uses an invalid target" at compile. Add a `self` node and connect it.
- `widget.add` of a panel (ScrollBox, VerticalBox) is not marked as variable: `set_widget var=true` before a `variable_get`.
- A widget named like a `UPROPERTY` of the C++ parent breaks compilation ("Tried to create a property … already exists").
- A new Blueprint function can only be called after a compile (even without saving).
- A `cast` output pin has spaces (`AsWB Save Row`); the inline `connect` of `add_node` ignores it silently: use `connect` separately.
- `Array_Length` on a typed array stays "undetermined": prefer a function without wildcards (`PanelWidget.GetChildrenCount`).
- `delete_nodes` over RPC needs full GUIDs; 8-char prefixes are ignored ("deleted 0").
- `clone_widget` renames children with a doubled suffix (`VerticalBox_Language_Language`): rename afterwards.
- `blueprint_component add` with `parent` = an **inherited native** component (`CharacterMesh0`) is ignored and the component hangs from the root. Attach to an SCS component instead. A SkeletalMeshComponent's mesh must be set in `SkeletalMesh` **and** `SkinnedAsset`. Verify with `inspect_blueprint detail=components` after saving.
- `blueprint_variable` only touches variables declared in the Blueprint. Native defaults of a BP (e.g. `GameSessionClass` of a GameMode) need an editor Python script (`unreal.get_default_object(bp.generated_class())`, `set_editor_property`, `EditorAssetLibrary.save_asset`).
- Non-ASCII characters (ñ, accents) break over the RPC ("Espa?l"). Keep ASCII in edits and put the real text in through localization or C++.
- `FText` written by Python `set_editor_property` is culture-invariant and the localization gatherer skips it.
- `preview_widget` does not apply UMG DPI scale nor Windows scaling: to judge a real layout, capture the standalone game at two resolutions.
- If the user deletes a widget in the Designer, nodes that targeted it silently switch to `self` (no compile error). Look for unconnected `self` targets on `Widget.*` calls.

## Build
- Unity builds: helpers in an anonymous namespace with the same name in two `.cpp` files of the same module collide (C2084). Unique names per file.
- Graphs built by the bridge end up with nodes piled up. Lay them out (or tell the user) before handing the asset to a human.
