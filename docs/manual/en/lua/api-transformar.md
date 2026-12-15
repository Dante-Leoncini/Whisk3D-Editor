# Move, rotate and scale in 3D

| Function | What it does |
|---|---|
| `getPosition(obj) → x, y, z`, `getLocalPosition(obj) → x, y, z` | Local position relative to the parent. |
| `getPositionX(obj)`, `getPositionY(obj)`, `getPositionZ(obj)` | Local position on a single axis. |
| `getGlobalPosition(obj) → x, y, z` | World position of the object origin, including its parent transforms. |
| `getGlobalPositionX(obj)`, `getGlobalPositionY(obj)`, `getGlobalPositionZ(obj)` | World position on a single axis. |
| `setPosition(obj, x, y, z)` | Puts it in an exact place (ignores physics). |
| `move(obj, dx, dy, dz)` | Moves it from where it is (use it with `dt`). |
| `getRotation(obj) → x, y, z` | Local rotation in degrees, as shown in Transform. |
| `setRotation(obj, x, y, z [, order])` | Exact rotation, the same one as in the Transform card. `order` chooses the order in which the axes are applied, for example `"ZXY"` (first the heading around the vertical, like a vehicle). |
| `getRotationX(obj)`, `getRotationY(obj)`, `getRotationZ(obj) → degrees` | The rotation of a single axis. `getRotationZ` is the turn around the vertical. |
| `getGlobalRotation(obj) → x, y, z` | World rotation in degrees, including parent transforms. Returns `nil` for a mirrored or collapsed transform. |
| `getGlobalRotationX(obj)`, `getGlobalRotationY(obj)`, `getGlobalRotationZ(obj)` | World rotation around a single axis in degrees. |
| `setRotationX(obj, g)`, `setRotationY(obj, g)`, `setRotationZ(obj, g)` | Changes a single axis; the other two stay the same. For example, `setRotationZ(obj, getRotationZ(obj) + 90 * dt)` spins it around the vertical. |
| `rotate(obj, dx, dy, dz)` | Rotates it around its own axes. |
| `rotateTowards(obj, dx, dy [, factor])` | Turns it smoothly toward a direction on the floor (X and Y). |
| `lookAt(obj, x, y, z)` | Points it at a point (the front of a camera). |
| `getScale(obj) → sx, sy, sz` | Its scale. |
| `setScale(obj, s [, sy, sz])` | Exact scale; with a single number it scales uniformly. |
| `scale(obj, f)` | Multiplies the current scale. |
| `worldPoint(obj [, x, y, z]) → x, y, z` | Converts a local point to world coordinates. Each omitted coordinate defaults to zero. `worldPoint(obj)` gives the world position of the object origin. |
| `isVisible(obj) → bool`, `setVisible(obj, bool)` | Shows or hides it. A hidden object stops receiving `update`. |
| `setTint(obj, r, g, b [, a])` | Changes its color (values from 0 to 1). |
