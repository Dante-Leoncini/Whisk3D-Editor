# Text objects

Choose **Add → Text** in the 3D View. The lowercase **a** icon identifies text objects. Select the object and press **Tab** or choose **Edit Mode**. The caret appears between the letters in the same viewport. Canvas text works the same way in the 2D Editor. Click to place the caret, drag to select, or use Shift with the arrow keys to extend a selection. You can copy, cut and paste across lines. On a phone, tap the text to show the keyboard. Press **Tab** or **Esc** to finish.

## Appearance and geometry

**Solid Text** builds faces and side walls from the outlines of a TTF or OTF font. Set **Depth** for extrusion and choose a project material. Turn **Solid Text** off for a sprite using the font atlas. Both forms can be transformed in world space. A text object parented to a **UI** uses the 2D canvas instead.

Set the font, bold, italic, horizontal and vertical alignment in the text properties. **Character Spacing** and **Line Spacing** are multipliers. A value of 1 uses the font’s metrics.

The default resolution is **3 segments per curve in the viewport and 8 in the final render**. Increase the resolution to smooth curved letters. Choose **Object → Convert to Mesh** to edit the preview geometry as vertices and faces. Duplicate the object first if you also want to keep an editable text version.

## Animate the content

Enter the first string and insert a key with the diamond beside **Text**. Go to another frame, edit the string and insert another key. The **Text** channel appears in the dope sheet. Text keys always use constant interpolation and hold each string until the next key.

## Lua

Attach this script to a text object.

```lua
function start()
    local sign = self()
    setText(sign, "Lap 1\nof 3")
    setTextStyle(sign, {
        solid = true, depth = 0.08, size = 1.2,
        bold = true, italic = false, alignX = 1,
        spacing = 1.05, lineSpacing = 1.15
    })
end
```

**getText(object)** returns the current string. **setTextStyle(object, table)** updates the supplied fields.

| Field | Values |
| --- | --- |
| `solid`, `bold`, `italic` | Booleans |
| `size`, `depth` | Size and extrusion depth |
| `resolution`, `renderResolution` | 1–32 segments per curve |
| `alignX` | 0 left, 1 center, 2 right |
| `alignY` | 0 top, 1 center, 2 bottom |
| `spacing`, `lineSpacing` | Character and line spacing |
| `font`, `bitmapFont` | Project font or bitmap atlas path |
| `material` | Project material name for solid text |

A sprite uses the glyphs in its atlas. For solid text choose a font that covers the characters you need.
