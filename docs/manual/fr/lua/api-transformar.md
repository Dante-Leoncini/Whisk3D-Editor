# Déplacer, faire pivoter et mettre à l'échelle en 3D

| Fonction | Ce qu'elle fait |
|---|---|
| `getPosition(obj) → x, y, z`, `getLocalPosition(obj) → x, y, z` | Position locale par rapport au parent. |
| `getPositionX(obj)`, `getPositionY(obj)`, `getPositionZ(obj)` | Position locale sur un seul axe. |
| `getGlobalPosition(obj) → x, y, z` | Position mondiale de l’origine de l’objet, avec les transformations de ses parents. |
| `getGlobalPositionX(obj)`, `getGlobalPositionY(obj)`, `getGlobalPositionZ(obj)` | Position mondiale sur un seul axe. |
| `setPosition(obj, x, y, z)` | Le place à un endroit précis (ignore la physique). |
| `move(obj, dx, dy, dz)` | Le décale depuis sa position actuelle (utilisez-la avec `dt`). |
| `getRotation(obj) → x, y, z` | Rotation locale en degrés, comme dans Transformer. |
| `setRotation(obj, x, y, z [, order])` | Rotation exacte, la même que celle de la carte Transformer. `order` permet de choisir dans quel ordre les axes sont appliqués, par exemple `"ZXY"` (d'abord le cap autour de la verticale, comme un véhicule). |
| `getRotationX(obj)`, `getRotationY(obj)`, `getRotationZ(obj) → degrés` | La rotation d'un seul axe. `getRotationZ` est la rotation autour de la verticale. |
| `getGlobalRotation(obj) → x, y, z` | Rotation mondiale en degrés, avec les transformations des parents. Renvoie `nil` si la transformation est réfléchie ou si un axe est écrasé. |
| `getGlobalRotationX(obj)`, `getGlobalRotationY(obj)`, `getGlobalRotationZ(obj)` | Rotation mondiale sur un seul axe, en degrés. |
| `setRotationX(obj, g)`, `setRotationY(obj, g)`, `setRotationZ(obj, g)` | Change un seul axe ; les deux autres restent pareils. Par exemple, `setRotationZ(obj, getRotationZ(obj) + 90 * dt)` le fait tourner autour de la verticale. |
| `rotate(obj, dx, dy, dz)` | Le fait tourner sur ses propres axes. |
| `rotateTowards(obj, dx, dy [, factor])` | Le fait tourner en douceur vers une direction au sol (X et Y). |
| `lookAt(obj, x, y, z)` | L'oriente vers un point (l'avant d'une caméra). |
| `getScale(obj) → sx, sy, sz` | Son échelle. |
| `setScale(obj, s [, sy, sz])` | Échelle exacte ; avec un seul nombre, met à l'échelle uniformément. |
| `scale(obj, f)` | Multiplie l'échelle actuelle. |
| `worldPoint(obj [, x, y, z]) → x, y, z` | Convertit un point local en coordonnées mondiales. Chaque coordonnée omise vaut zéro. `worldPoint(obj)` renvoie la position mondiale de l’origine. |
| `isVisible(obj) → bool`, `setVisible(obj, bool)` | L'affiche ou le masque. Un objet masqué ne reçoit plus `update`. |
| `setTint(obj, r, g, b [, a])` | Change sa couleur (valeurs de 0 à 1). |
