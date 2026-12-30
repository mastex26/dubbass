// Desmos-like formula compiler: text -> small stack program. No dependencies.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace desmo {

struct Vars { double x = 0, t = 0, chaos = 0, a = 0, b = 0, c = 0, d = 0; };

class Formula {
    enum Op { Num, VX, VT, VChaos, VA, VB, VC, VD, Add, Sub, Mul, Div, Pow, Mod, Neg,
              Sin, Cos, Tan, Asin, Acos, Atan, Sinh, Cosh, Tanh, Abs, Sqrt, Exp, Log10, Ln, Floor, Ceil, Round, Frac, Sign,
              Min, Max, Clamp };
    struct Ins { Op op; double value; };
    std::vector<Ins> code;
    std::string src, err; size_t pos = 0; int nesting = 0;

    void skip() { while (pos < src.size() && std::isspace((unsigned char)src[pos])) ++pos; }
    bool eat(char c) { skip(); if (pos < src.size() && src[pos] == c) { ++pos; return true; } return false; }
    void fail(const std::string& m) { if (err.empty()) err = m; }
    void emit(Op o, double v = 0) { code.push_back({o, v}); }

    void expr() {
        if (++nesting > 64) { fail("too deeply nested"); return; }
        term();
        while (err.empty()) { if (eat('+')) { term(); emit(Add); } else if (eat('-')) { term(); emit(Sub); } else break; }
        --nesting;
    }
    bool startsPrimary() { skip(); if (pos >= src.size()) return false; const unsigned char c = src[pos]; return std::isalnum(c) || c == '(' || c == '.'; }
    void term() {
        unary();
        while (err.empty()) {
            if (eat('*')) { unary(); emit(Mul); }
            else if (eat('/')) { unary(); emit(Div); }
            else if (eat('%')) { unary(); emit(Mod); }
            else if (startsPrimary()) { power(); emit(Mul); }     // 2x, 3sin(x)
            else break;
        }
    }
    void unary() {
        if (++nesting > 64) { fail("too deeply nested"); return; }
        if (eat('-')) { unary(); emit(Neg); } else if (eat('+')) unary(); else power();
        --nesting;
    }
    void power() { primary(); if (err.empty() && eat('^')) { unary(); emit(Pow); } }
    void primary() {
        skip();
        if (pos >= src.size()) { fail("unexpected end"); return; }
        const char c = src[pos];
        if (std::isdigit((unsigned char)c) || c == '.') {
            double v = 0, scale = 1; bool dot = false, any = false;
            for (; pos < src.size(); ++pos) {
                const char ch = src[pos];
                if (std::isdigit((unsigned char)ch)) { any = true; if (dot) { scale /= 10; v += (ch - '0') * scale; } else v = v * 10 + (ch - '0'); }
                else if (ch == '.' && !dot) dot = true; else break;
            }
            if (!any) fail("bad number"); else emit(Num, v);
            return;
        }
        if (eat('(')) { expr(); if (!eat(')')) fail("missing )"); return; }
        if (std::isalpha((unsigned char)c)) {
            std::string w; while (pos < src.size() && std::isalpha((unsigned char)src[pos])) w += (char)std::tolower((unsigned char)src[pos++]);
            struct F { const char* name; Op op; int args; };
            static const F fs[] = {{"sin",Sin,1},{"cos",Cos,1},{"tan",Tan,1},{"asin",Asin,1},{"acos",Acos,1},{"atan",Atan,1},{"sinh",Sinh,1},
                {"cosh",Cosh,1},{"tanh",Tanh,1},{"abs",Abs,1},{"sqrt",Sqrt,1},{"exp",Exp,1},{"log",Log10,1},{"ln",Ln,1},{"floor",Floor,1},
                {"ceil",Ceil,1},{"round",Round,1},{"frac",Frac,1},{"sign",Sign,1},{"mod",Mod,2},{"min",Min,2},{"max",Max,2},{"pow",Pow,2},{"clamp",Clamp,3}};
            for (const auto& f : fs) if (w == f.name) {
                if (!eat('(')) { fail(w + " needs ( )"); return; }
                for (int i = 0; i < f.args; ++i) { if (i && !eat(',')) { fail(w + ": not enough arguments"); return; } expr(); }
                if (!eat(')')) fail("missing )");
                emit(f.op); return;
            }
            if (w == "pi") { emit(Num, 3.14159265358979323846); return; }
            if (w == "chaos") { emit(VChaos); return; }
            // a run of single-letter names, e.g. "ax" means a*x
            for (size_t i = 0; i < w.size(); ++i) {
                const std::string names = "xtabcd"; const size_t k = names.find(w[i]);
                if (w[i] == 'e') emit(Num, 2.71828182845904523536);
                else if (k == std::string::npos) { fail("unknown name: " + w); return; }
                else { static const Op ops[] = {VX, VT, VA, VB, VC, VD}; emit(ops[k]); }
                if (i) emit(Mul);
            }
            return;
        }
        fail(std::string("unexpected '") + c + "'");
    }

public:
    bool compile(const std::string& text) {
        code.clear(); err.clear(); pos = 0; nesting = 0;
        const size_t eq = text.find('=');
        src = eq == std::string::npos ? text : text.substr(eq + 1);
        if (src.size() > 400) { err = "formula too long"; return false; }
        expr(); skip();
        if (err.empty() && pos < src.size()) err = "unexpected text at end";
        return err.empty();
    }
    const std::string& error() const { return err; }

    double eval(const Vars& v) const {
        double s[256]; int n = 0;
        for (const auto& i : code) {
            double& top = s[n > 0 ? n - 1 : 0];
            switch (i.op) {
                case Num: s[n++] = i.value; break;   case VX: s[n++] = v.x; break;   case VT: s[n++] = v.t; break;
                case VChaos: s[n++] = v.chaos; break; case VA: s[n++] = v.a; break;  case VB: s[n++] = v.b; break;
                case VC: s[n++] = v.c; break;        case VD: s[n++] = v.d; break;
                case Add: s[n-2] += s[n-1]; --n; break; case Sub: s[n-2] -= s[n-1]; --n; break;
                case Mul: s[n-2] *= s[n-1]; --n; break; case Div: s[n-2] /= s[n-1]; --n; break;
                case Pow: s[n-2] = std::pow(s[n-2], s[n-1]); --n; break;
                case Mod: s[n-2] = s[n-2] - s[n-1] * std::floor(s[n-2] / s[n-1]); --n; break;
                case Min: s[n-2] = std::min(s[n-2], s[n-1]); --n; break; case Max: s[n-2] = std::max(s[n-2], s[n-1]); --n; break;
                case Clamp: s[n-3] = std::min(std::max(s[n-3], s[n-2]), s[n-1]); n -= 2; break;
                case Neg: top = -top; break;          case Sin: top = std::sin(top); break;  case Cos: top = std::cos(top); break;
                case Tan: top = std::tan(top); break; case Asin: top = std::asin(top); break; case Acos: top = std::acos(top); break;
                case Atan: top = std::atan(top); break; case Sinh: top = std::sinh(top); break; case Cosh: top = std::cosh(top); break;
                case Tanh: top = std::tanh(top); break; case Abs: top = std::fabs(top); break; case Sqrt: top = std::sqrt(top); break;
                case Exp: top = std::exp(top); break; case Log10: top = std::log10(top); break; case Ln: top = std::log(top); break;
                case Floor: top = std::floor(top); break; case Ceil: top = std::ceil(top); break; case Round: top = std::round(top); break;
                case Frac: top = top - std::floor(top); break; case Sign: top = (top > 0) - (top < 0); break;
            }
        }
        return n == 1 ? s[0] : std::nan("");
    }
};
}
