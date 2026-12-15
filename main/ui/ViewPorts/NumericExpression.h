#ifndef W3D_NUMERIC_EXPRESSION_H
#define W3D_NUMERIC_EXPRESSION_H

#include <string>

// Operaciones básicas y números con punto decimal, independientemente del idioma.
bool W3dEvalExpr(const std::string& text, double& value);
bool W3dEvalExpr(const std::string& text, float& value);

#endif
