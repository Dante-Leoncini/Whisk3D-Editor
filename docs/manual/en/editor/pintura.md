# Paint modes

> [!NOTE]
> The three paint modes are **for 3D meshes only**: they don't appear with cameras, lights, armatures, curves or 2D elements. While painting, clicking doesn't change the selection; to paint another object, pick it in the Outliner.

## What the three have in common

| Function | Description | How to use it |
|---|---|---|
| Paint | Paints only the front-facing faces that are visible (with X-Ray, also the ones behind). Each stroke is one undo step. | Click and drag |
| Radius | The brush size in pixels. When you change it, a circle with the real size appears in the center of the view. | Draggable bar above the toolbar, or **Shift + drag** sideways on the view (the circle stays where you pressed) |
| Value | The brush intensity. | Draggable bar |
| Falloff | How the brush edge is softened; you can draw your own curve. | Falloff button |
| View (touch) | On: your finger navigates. Off: your finger paints. | Monitor-shaped button |

## What was hidden in Edit Mode

Whatever you hid in Edit Mode (<kbd>H</kbd>) stays hidden while painting: it isn't shown nor painted, so you can work comfortably on the rest. The **eye** of the bottom bar (closed by default) shows it: open, the hidden geometry is visible and can be painted.

## Weight Paint

Paints how much a bone influences each vertex (blue = none, red = full). It's what makes the mesh deform properly with the armature.

| Function | Description |
|---|---|
| Brush mode | Add (+), Subtract (−) or Set (=, sets the exact value). |
| Vertex group | Which group (bone) is painted; you can add groups. If there are none, the first stroke creates one. |
| Markers | Shows a small square per vertex; the brush acts only on them. |
| Selected only | Protects what isn't selected (it looks darkened). |

## Vertex Paint

Paints colors on the vertices of a **3D mesh** (it doesn't work for images or 2D elements: that's what Texture Paint is for). It's very lightweight and it's the recommended way to add color on the N95.

| Function | Description |
|---|---|
| Color | Opens the color picker (RGB, HSV, hexadecimal or a palette index). |
| Per-Vertex / Per-Corner | Per vertex, the color is shared between faces; per corner, each face can have its own (hard edges). |
| Color layer | Choose or create color layers. |
| Markers / Selected only | Same as in Weight Paint. |

## Texture Paint

Paints directly on the 3D object, and the stroke ends up on its texture. In this mode the mesh shows **with its texture** even when the view is in Solid or Wireframe (so you see what you paint). With modifiers you paint what you see: the **mirror** side too (the mirrored faces share the texture, so both sides get painted at once).

| Function | Description |
|---|---|
| Automatic texture | If the mesh has no texture, one is created automatically on the first stroke: its own material, automatic UVs and a 1024×1024 image (256×256 on the N95) in the material's color. |
| Color, falloff, radius, value | As in the other modes. |
| Brush | The menu (in the bottom bar, or **right click** on the view) is a grid with a preview of each brush: **Basic**, **Pixel Art** (paints whole texels; its size goes in the radius row), **Clone** and the MyPaint brush groups (pencils, charcoal, watercolor…; the pencil uses pressure and tilt). Previews only take memory while painting. |
| Texel | Shows the exact square (the texel, in perspective) that will be painted before you press: ideal for pixel art. |
| Clone | Copies the texture from another place of itself. **Ctrl + click** picks where to copy from (in the UV editor, or on the mesh); the first stroke fixes the distance and the next ones keep it. In the UV editor you see two circles: the source one has a cross. It always clones in the image, even when painting in 3D. |
| Stencil | An image over the view, semi-transparent, that the brush paints **through**: the color comes from the image, not from the brush, and its transparency cuts. Pick it in the bottom bar (**No stencil** / a grid with the project textures / Load Image…). It stays fixed on screen while you orbit; looking **through the camera** it sticks to the camera frame (the camera zoom and pan carry it). With the **move** toggle (the cross) you move, rotate and scale it: the gizmo or dragging it with your finger (touch), **G / R / S** on PC or **1 / 2 / 3** on the N95; without it, it stays fixed and you paint. The **blend** says how its color goes in: Normal, Multiply, Darken, Lighten, Screen, Sum, Subtract or Overlay. Works in the 3D view and in the UV editor. |
| Colors | The bottom bar: the **history** (colors used) or a project **palette**. Click picks; **right click** (or holding the finger) opens copy, paste, duplicate, **edit** (the color picker) and delete. |
| Eyedropper | Holding **Ctrl**, a click takes a color (in any view). Over what you paint (the mesh, the UV editor image) it takes the **real texture color**, without lighting or anything drawn on top; elsewhere, the screen color. While it's armed the brush circle, the texel and the veil are hidden. A simple click takes one point; **pressing and dragging** grows a circle (centered where you pressed) and takes the **average** of what's inside, shown next to the cursor; releasing confirms. The picked color goes first in the history. It's also in the color picker (the button under the preview). With the Clone brush, Ctrl + click is the source. |
| Color picker | **Right click** on the **current** color (the bottom half of the preview) gives **Copy** and **Paste**; on the original, only Copy. It uses the same clipboard as the bar colors (and the system `#RRGGBB`). |
| Selected only | The dashed rectangle button: the brush paints **only the faces selected** in Edit Mode; the rest looks darkened (only where it's visible: what another face or object covers isn't darkened). The mirror follows its face. Works in the 3D view and in the UV editor. |
| Stencil tab | In Properties, while painting the texture, a **Stencil** tab shows up (texture icon): the image, the blend, **Move** (the gizmo), the position, the rotation in degrees, the size, the opacity it's shown with and **Reset**. It follows the stencil even when you move it with the gizmo or the keyboard. |
| Save Texture | The paint lives in memory until it's saved. The floppy disk turns green if there are unsaved changes. Options: Save, Save As..., Save inside the .w3d and Save outside the .w3d... |
