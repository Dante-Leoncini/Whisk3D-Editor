# 3D में मूव, रोटेट और स्केल करना

| फ़ंक्शन | क्या करता है |
|---|---|
| `getPosition(obj) → x, y, z`, `getLocalPosition(obj) → x, y, z` | पैरेंट के सापेक्ष स्थानीय स्थिति। |
| `getPositionX(obj)`, `getPositionY(obj)`, `getPositionZ(obj)` | किसी एक अक्ष पर स्थानीय स्थिति। |
| `getGlobalPosition(obj) → x, y, z` | पैरेंट की ट्रांसफ़ॉर्मेशन सहित ऑब्जेक्ट के मूल बिंदु की वैश्विक स्थिति। |
| `getGlobalPositionX(obj)`, `getGlobalPositionY(obj)`, `getGlobalPositionZ(obj)` | किसी एक अक्ष पर वैश्विक स्थिति। |
| `setPosition(obj, x, y, z)` | उसे एक सटीक जगह पर रखता है (फ़िज़िक्स को अनदेखा करता है)। |
| `move(obj, dx, dy, dz)` | उसे उसकी मौजूदा जगह से खिसकाता है (इसे `dt` के साथ इस्तेमाल करें)। |
| `getRotation(obj) → x, y, z` | स्थानीय घुमाव, डिग्री में, जैसा Transform में दिखता है। |
| `setRotation(obj, x, y, z [, order])` | सटीक रोटेशन, वही जो Transform कार्ड में है। `order` से चुना जाता है कि अक्ष किस क्रम में लागू हों, उदाहरण के लिए `"ZXY"` (पहले ऊर्ध्वाधर अक्ष के चारों ओर दिशा, जैसे किसी वाहन में)। |
| `getRotationX(obj)`, `getRotationY(obj)`, `getRotationZ(obj) → डिग्री` | सिर्फ़ एक अक्ष का घुमाव। `getRotationZ` खड़ी धुरी के चारों ओर का घुमाव है। |
| `getGlobalRotation(obj) → x, y, z` | पैरेंट की ट्रांसफ़ॉर्मेशन सहित वैश्विक घुमाव, डिग्री में। मिरर की गई ट्रांसफ़ॉर्मेशन या शून्य स्केल वाले अक्ष पर `nil` देता है। |
| `getGlobalRotationX(obj)`, `getGlobalRotationY(obj)`, `getGlobalRotationZ(obj)` | किसी एक अक्ष पर वैश्विक घुमाव, डिग्री में। |
| `setRotationX(obj, g)`, `setRotationY(obj, g)`, `setRotationZ(obj, g)` | सिर्फ़ एक अक्ष बदलता है; बाकी दो वैसे ही रहते हैं। जैसे `setRotationZ(obj, getRotationZ(obj) + 90 * dt)` उसे खड़ी धुरी के चारों ओर घुमाता है। |
| `rotate(obj, dx, dy, dz)` | उसे उसके अपने अक्षों पर घुमाता है। |
| `rotateTowards(obj, dx, dy [, factor])` | उसे फ़र्श पर किसी दिशा (X और Y) की ओर धीरे-धीरे घुमाता है। |
| `lookAt(obj, x, y, z)` | उसे किसी पॉइंट की ओर करता है (कैमरे का सामने वाला हिस्सा)। |
| `getScale(obj) → sx, sy, sz` | उसका स्केल। |
| `setScale(obj, s [, sy, sz])` | सटीक स्केल; सिर्फ़ एक संख्या देने पर सभी दिशाओं में बराबर स्केल करता है। |
| `scale(obj, f)` | मौजूदा स्केल को गुणा करता है। |
| `worldPoint(obj [, x, y, z]) → x, y, z` | स्थानीय बिंदु को वर्ल्ड कोऑर्डिनेट में बदलता है। छोड़ा गया हर कोऑर्डिनेट शून्य होता है। `worldPoint(obj)` ऑब्जेक्ट के मूल बिंदु की वैश्विक स्थिति देता है। |
| `isVisible(obj) → bool`, `setVisible(obj, bool)` | उसे दिखाता या छिपाता है। छिपे हुए ऑब्जेक्ट को `update` मिलना बंद हो जाता है। |
| `setTint(obj, r, g, b [, a])` | उसका रंग बदलता है (0 से 1 तक की वैल्यू)। |
