# HUD editor

Open **Settings → Game → HUD Editor** from the title screen or **HUD Editor** from the pause menu. You can also run `hudedit` during a match. The main menu opens a small local arena with a fixed camera. In a live match, the editor uses the current view and the match continues.

- Choose **Vamp / Classic** or **Race** to edit its own layout. Select a group in the list or click its outline. Health and armor have independent settings. Crosshair and hit-direction options are in **Settings → Game**.
- Drag the outline to move an element, or enter its X or Y offset in the right panel. Use the wheel or the **Size %** field to resize it. Select **Visible** to show or hide the group in-game.
- Click a field, type a value and press Enter. Use six hexadecimal digits for a colour. Health has an optional three-colour scale with separate low and medium thresholds. While editing a health colour or threshold, the sample uses that HP band.
- Switching tabs keeps both drafts. **Save & exit** saves both layouts. **Cancel** discards the drafts. **Reset element** restores the selected element. **Reset layout** restores the current mode.

Tab cycles the elements. Arrow keys nudge the selected element. Shift makes the movement larger. Enter saves when no field is active. Escape closes the editor and discards unsaved edits.

The preview frames follow the rendered HUD samples. Saved layouts are selected automatically by game mode. An existing v1, v2 or v3 profile supplies the initial layout for both modes.
