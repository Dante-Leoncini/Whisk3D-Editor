# 2D Editor

For building game interfaces, HUDs and 2D games: texts, images, rectangles, containers, 9-slices, buttons and videos.

| Function | Description | Shortcut |
|---|---|---|
| Add | Text, Image, Rectangle, Container, Slice 9, Button, Expand, Video; Import w3dui. | Add menu |
| Select | A click picks (dragging moves); <kbd>Shift</kbd>+click adds; clicking on empty space deselects. | Click; <kbd>A</kbd> / <kbd>Alt+A</kbd> / <kbd>Ctrl+I</kbd> |
| Move / Rotate / Scale | <kbd>X</kbd> / <kbd>Y</kbd> lock the axis; you can type the value. | <kbd>G</kbd> / <kbd>R</kbd> / <kbd>S</kbd> |
| Resize | The grab handles of the active element. | Drag |
| Duplicate / Delete | Offset copy, left grabbed / deletes with confirmation. | <kbd>Shift+D</kbd> / <kbd>X</kbd> |
| Set Parent / Clear Parent | The selection becomes a child of the active element, or hangs from the UI again. | Object menu |
| 2D Cursor | Placed with <kbd>Shift</kbd>+click on empty space. | <kbd>Shift</kbd>+click |
| Game View | The canvas looks exactly as it will on the device, without guides. | <kbd>Num0</kbd> (<kbd>Esc</kbd> exits) |
| Frame / Zoom 1:1…4:1 | Frames the selection; exact pixel-to-pixel zoom. | <kbd>Num.</kbd> / View menu |

## Pixel-art touch buttons

In the **Button** card, load the artwork into **Icon** and turn **Filtering** off for nearest-neighbor sampling. For an atlas, **U0, V0, U1, V1** select the icon's corners from 0 to 1, measured from the top left. For the first of two equally wide sprites placed side by side, enter `0, 0, 0.5, 1`. In Lua, use `setUVRect(button, 0, 0, 0.5, 1)` for the same region.

To keep a 32 × 16 icon at 32 × 16 canvas pixels, clear **Text**, set **Unit → Pixels** and set **Padding** to zero. For a row or column, select **Fit → Minimum** on the container and turn **Expand** off on the button. The icon shrinks proportionally if its cell is smaller. Choose **Scaled** to size the icon relative to the shorter canvas dimension. The layout handles this automatically, without a Lua call to `getScale()`.

**Texture** draws a nine-slice background. When the background is the button's only artwork, its **Width** and **Height** are editable in the same card. Use **Icon** for a d-pad or transparent sprite whose interior pixels should stay in proportion.
