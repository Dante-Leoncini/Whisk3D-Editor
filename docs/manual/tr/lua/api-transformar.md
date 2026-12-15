# 3D'de taşıma, döndürme ve ölçekleme

| Fonksiyon | Ne yapar |
|---|---|
| `getPosition(obj) → x, y, z`, `getLocalPosition(obj) → x, y, z` | Üst nesneye göre yerel konum. |
| `getPositionX(obj)`, `getPositionY(obj)`, `getPositionZ(obj)` | Tek eksendeki yerel konum. |
| `getGlobalPosition(obj) → x, y, z` | Üst nesnelerin dönüşümleri dahil, nesnenin başlangıç noktasının dünya konumu. |
| `getGlobalPositionX(obj)`, `getGlobalPositionY(obj)`, `getGlobalPositionZ(obj)` | Tek eksendeki dünya konumu. |
| `setPosition(obj, x, y, z)` | Onu tam bir konuma yerleştirir (fiziği yok sayar). |
| `move(obj, dx, dy, dz)` | Onu bulunduğu yerden kaydırır (`dt` ile kullan). |
| `getRotation(obj) → x, y, z` | Dönüştür kartında gösterilen yerel dönüş, derece cinsinden. |
| `setRotation(obj, x, y, z [, order])` | Tam dönüş, Dönüştür kartındakiyle aynı. `order` ile eksenlerin hangi sırayla uygulanacağı seçilir, örneğin `"ZXY"` (önce dikey eksen etrafındaki yön, bir araçtaki gibi). |
| `getRotationX(obj)`, `getRotationY(obj)`, `getRotationZ(obj) → derece` | Tek bir eksenin dönüşü. `getRotationZ`, dikey eksen etrafındaki dönüştür. |
| `getGlobalRotation(obj) → x, y, z` | Üst nesnelerin dönüşümleri dahil dünya dönüşü, derece cinsinden. Dönüşüm aynalıysa veya bir eksen çökmüşse `nil` döndürür. |
| `getGlobalRotationX(obj)`, `getGlobalRotationY(obj)`, `getGlobalRotationZ(obj)` | Tek eksendeki dünya dönüşü, derece cinsinden. |
| `setRotationX(obj, g)`, `setRotationY(obj, g)`, `setRotationZ(obj, g)` | Yalnızca bir ekseni değiştirir; diğer ikisi aynı kalır. Örneğin `setRotationZ(obj, getRotationZ(obj) + 90 * dt)` onu dikey eksen etrafında döndürür. |
| `rotate(obj, dx, dy, dz)` | Onu kendi eksenleri etrafında döndürür. |
| `rotateTowards(obj, dx, dy [, factor])` | Onu zemindeki bir yöne (X ve Y) doğru yumuşakça döndürür. |
| `lookAt(obj, x, y, z)` | Onu bir noktaya doğru yöneltir (bir kameranın önü). |
| `getScale(obj) → sx, sy, sz` | Ölçeği. |
| `setScale(obj, s [, sy, sz])` | Tam ölçek; tek bir sayıyla eşit oranda ölçekler. |
| `scale(obj, f)` | Geçerli ölçeği çarpar. |
| `worldPoint(obj [, x, y, z]) → x, y, z` | Yerel bir noktayı dünya koordinatlarına çevirir. Verilmeyen her koordinat sıfırdır. `worldPoint(obj)` başlangıç noktasının dünya konumunu döndürür. |
| `isVisible(obj) → bool`, `setVisible(obj, bool)` | Onu gösterir ya da gizler. Gizli bir nesne artık `update` çağrısı almaz. |
| `setTint(obj, r, g, b [, a])` | Rengini değiştirir (0 ile 1 arası değerler). |
