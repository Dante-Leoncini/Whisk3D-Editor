#include "ViewPorts/NumericExpression.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace {

bool IsDigit(char c) {
    return c >= '0' && c <= '9';
}

class ExpressionParser {
public:
    explicit ExpressionParser(const char* text) : cursor(text), valid(true) {}

    bool Read(double& result) {
        SkipSpace();
        if (!*cursor) {
            result = 0;
            return true;
        }
        const double value = Sum();
        SkipSpace();
        if (!valid || *cursor || !(value >= -DBL_MAX && value <= DBL_MAX)) return false;
        result = value;
        return true;
    }

private:
    const char* cursor;
    bool valid;

    void SkipSpace() {
        while (*cursor == ' ' || *cursor == '\t' || *cursor == '\r' || *cursor == '\n') ++cursor;
    }

    double Sum() {
        double value = Product();
        while (valid) {
            SkipSpace();
            const char operation = *cursor;
            if (operation != '+' && operation != '-') break;
            ++cursor;
            const double right = Product();
            value += operation == '+' ? right : -right;
        }
        return value;
    }

    double Product() {
        double value = Operand();
        while (valid) {
            SkipSpace();
            const char operation = *cursor;
            if (operation != '*' && operation != '/') break;
            ++cursor;
            const double right = Operand();
            if (operation == '*') value *= right;
            else value = right == 0 ? 0 : value / right;
        }
        return value;
    }

    double Operand() {
        SkipSpace();
        double sign = 1;
        while (*cursor == '+' || *cursor == '-') {
            if (*cursor++ == '-') sign = -sign;
            SkipSpace();
        }
        if (*cursor != '(') return sign * Decimal();
        ++cursor;
        const double value = Sum();
        SkipSpace();
        if (*cursor == ')') ++cursor;
        else valid = false;
        return sign * value;
    }

    double Decimal() {
        const char* first = cursor;
        double value = 0;
        while (IsDigit(*cursor)) value = 10 * value + (*cursor++ - '0');
        bool hasDigits = cursor != first;
        if (*cursor == '.') {
            first = ++cursor;
            double place = 0.1;
            while (IsDigit(*cursor)) {
                value += place * (*cursor++ - '0');
                place *= 0.1;
            }
            hasDigits = hasDigits || cursor != first;
        }
        if (!hasDigits) {
            valid = false;
            return 0;
        }

        // Los campos también muestran valores en notación científica (%g).
        if (*cursor == 'e' || *cursor == 'E') {
            ++cursor;
            const bool negativeExponent = *cursor == '-';
            if (*cursor == '+' || *cursor == '-') ++cursor;
            if (!IsDigit(*cursor)) valid = false;
            int exponent = 0;
            while (IsDigit(*cursor))
                exponent = (std::min)(10000, 10 * exponent + (*cursor++ - '0'));
            if (value != 0) value *= std::pow(10.0, negativeExponent ? -exponent : exponent);
        }
        return value;
    }
};

} // namespace

bool W3dEvalExpr(const std::string& text, double& value) {
    ExpressionParser parser(text.c_str());
    return parser.Read(value);
}

bool W3dEvalExpr(const std::string& text, float& value) {
    double result;
    if (!W3dEvalExpr(text, result) || result < -FLT_MAX || result > FLT_MAX) return false;
    value = (float)result;
    return true;
}
