#include "VrmConstraint.h"
#include "animation/W3dVrm.h"
#include <cstdio>

static std::string Esc(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o;
}

std::string W3dVrmConstraintJson(const W3dVrmConstraint& c, int sourceNode) {
    char w[40]; snprintf(w, sizeof(w), "%.6g", (double)c.weight);
    char n[24]; snprintf(n, sizeof(n), "%d", sourceNode);
    std::string body = std::string("{\"sourceNode\":") + n;
    if (c.kind == "roll") body += ",\"rollAxis\":\"" + Esc(c.axis.empty() ? "X" : c.axis) + "\"";
    else if (c.kind == "aim") body += ",\"aimAxis\":\"" + Esc(c.axis.empty() ? "PositiveY" : c.axis) + "\"";
    body += std::string(",\"weight\":") + w + "}";
    const std::string kind = (c.kind == "roll" || c.kind == "aim") ? c.kind : std::string("rotation");
    return "{\"specVersion\":\"1.0\",\"constraint\":{\"" + kind + "\":" + body + "}}";
}
