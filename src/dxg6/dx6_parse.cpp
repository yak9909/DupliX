// DupliX 2 (Plan E): the parser (tokens -> syntax tree; from src/dxg5/dx5_parse.cpp). Precedence, low to high:
//   |>  ?:  ||  &&  == !=  < <= > >=  ..  + -  * / %  unary - !  **  postfix (call, .name, [k])
#include <algorithm>
#include <cctype>

#include "dxg6/lang_ast.h"

namespace dx5 {

namespace {

struct Parser {
    std::vector<Token> t;
    size_t i = 0;
    Diag err;
    bool failed = false;

    const Token& Peek(size_t k = 0) const { return t[std::min(i + k, t.size() - 1)]; }
    bool IsOp(const char* o, size_t k = 0) const { return Peek(k).kind == Token::Op && Peek(k).text == o; }
    bool FailAt(Pos p, const std::string& m)
    {
        if (!failed) {
            failed = true;
            err = {p, m};
        }
        return false;
    }
    bool Fail(const std::string& m) { return FailAt(Peek().pos, m); }
    static std::string What(const Token& k) { return k.kind == Token::End ? "the end" : "'" + k.text + "'"; }
    bool Expect(const char* o)
    {
        if (IsOp(o)) {
            i++;
            return true;
        }
        return Fail(std::string("expected '") + o + "', found " + What(Peek()));
    }

    std::unique_ptr<Expr> Make(Expr::Kind k, Pos p, std::string text = "")
    {
        auto e = std::make_unique<Expr>();
        e->kind = k, e->pos = p, e->text = std::move(text);
        return e;
    }

    // ---- expressions ----
    // a |> f(...) |> @{ ... }: the lowest. The left goes first into the right's named arguments as "|>".
    std::unique_ptr<Expr> ParseE()
    {
        auto a = Cond();
        while (a && IsOp("|>")) {
            std::string note;
            note.swap(t[i].note);
            i++;
            const Pos p = Peek().pos;
            auto f = Postfix();
            if (!f) return nullptr;
            if (f->kind != Expr::Call && f->kind != Expr::SetBlock) {
                FailAt(p, "the right of |> must be a call f(...) or @{ ... }");
                return nullptr;
            }
            f->note = std::move(note);
            f->named.insert(f->named.begin(), std::make_pair(std::string("|>"), std::move(a)));
            a = std::move(f);
        }
        return a;
    }

    std::unique_ptr<Expr> Cond()
    {
        auto c = Binary(0);
        if (!c) return nullptr;
        if (!IsOp("?")) return c;
        const Pos p = Peek().pos;
        i++;
        auto a = Cond();
        if (!a || !Expect(":")) return nullptr;
        auto b = Cond();
        if (!b) return nullptr;
        auto e = Make(Expr::Cond, p);
        e->args.push_back(std::move(c));
        e->args.push_back(std::move(a));
        e->args.push_back(std::move(b));
        return e;
    }

    static int Level(const std::string& op)
    {
        if (op == "||") return 1;
        if (op == "&&") return 2;
        if (op == "==" || op == "!=") return 3;
        if (op == "<" || op == "<=" || op == ">" || op == ">=") return 4;
        if (op == "..") return 5;
        if (op == "+" || op == "-") return 6;
        if (op == "*" || op == "/" || op == "%") return 7;
        return 0;
    }

    std::unique_ptr<Expr> Binary(int minLevel)
    {
        auto a = UnaryE();
        if (!a) return nullptr;
        for (;;) {
            if (Peek().kind != Token::Op) break;
            const int lv = Level(Peek().text);
            if (!lv || lv <= minLevel) break;
            const Token op = Peek();
            if (op.text == ".." && a->kind == Expr::Range) {
                Fail("a range cannot be the start of another range");
                return nullptr;
            }
            i++;
            auto b = Binary(lv);
            if (!b) return nullptr;
            auto e = op.text == ".." ? Make(Expr::Range, op.pos) : Make(Expr::Binary, op.pos, op.text);
            e->args.push_back(std::move(a));
            e->args.push_back(std::move(b));
            a = std::move(e);
        }
        return a;
    }

    std::unique_ptr<Expr> UnaryE()
    {
        if (IsOp("-") || IsOp("!")) {
            const Token op = Peek();
            i++;
            auto a = UnaryE();
            if (!a) return nullptr;
            auto e = Make(Expr::Unary, op.pos, op.text);
            e->args.push_back(std::move(a));
            return e;
        }
        return Power();
    }

    std::unique_ptr<Expr> Power()
    {
        auto a = Postfix();
        if (!a) return nullptr;
        if (!IsOp("**")) return a;
        const Pos p = Peek().pos;
        i++;
        auto b = UnaryE();  // right associative; -2 ** -1 reads the exponent's sign
        if (!b) return nullptr;
        auto e = Make(Expr::Binary, p, "**");
        e->args.push_back(std::move(a));
        e->args.push_back(std::move(b));
        return e;
    }

    std::unique_ptr<Expr> Postfix()
    {
        auto a = Primary();
        while (a) {
            const Pos p = Peek().pos;
            if (IsOp(".")) {
                i++;
                if (Peek().kind != Token::Ident) {
                    Fail("expected a name after '.', found " + What(Peek()));
                    return nullptr;
                }
                auto e = Make(Expr::Member, p, Peek().text);
                i++;
                e->args.push_back(std::move(a));
                a = std::move(e);
            } else if (IsOp("[")) {
                i++;
                auto k = ParseE();
                if (!k || !Expect("]")) return nullptr;
                auto e = Make(Expr::Index, p);
                e->args.push_back(std::move(a));
                e->args.push_back(std::move(k));
                a = std::move(e);
            } else {
                break;
            }
        }
        return a;
    }

    // `@` + the dotted name (one token): parent. (repeated) and world. belong to the attribute, and index.<digits>;
    // the rest are members (@position.x is Member(Attr position, x)).
    std::unique_ptr<Expr> AttrName(std::string* attr)
    {
        const Token k = Peek();
        if (k.kind != Token::Ident) {
            Fail("expected an attribute's name after '@', found " + What(k));
            return nullptr;
        }
        i++;
        std::vector<std::string> parts;
        for (size_t a = 0;;) {
            const size_t b = k.text.find('.', a);
            parts.push_back(k.text.substr(a, b == std::string::npos ? std::string::npos : b - a));
            if (b == std::string::npos) break;
            a = b + 1;
        }
        size_t used = 0;
        while (used < parts.size() && parts[used] == "parent") used++;
        if (used < parts.size() && parts[used] == "world") used++;
        if (used >= parts.size()) {
            FailAt(k.pos, "expected an attribute's name after '@" + k.text + "'");
            return nullptr;
        }
        size_t level = std::string::npos;  // the place of the digits of index.<digits>
        if (parts[used++] == "index" && used < parts.size() && parts[used].find_first_not_of("0123456789") == std::string::npos)
            level = used++;
        std::string name = parts[0];
        for (size_t j = 1; j < used; j++) name += "." + parts[j];
        for (size_t j = 0; j < parts.size(); j++)
            if (std::isdigit((unsigned char)parts[j][0]) && j != level) {
                FailAt(k.pos, "'" + parts[j] + "' in '@" + k.text + "' is not a name");
                return nullptr;
            }
        *attr = name;
        auto e = Make(Expr::Attr, k.pos, name);
        for (size_t j = used; j < parts.size(); j++) {
            auto m = Make(Expr::Member, k.pos, parts[j]);
            m->args.push_back(std::move(e));
            e = std::move(m);
        }
        return e;
    }

    // @{ @x = e; @y = e }: the last ';' may be left out
    std::unique_ptr<Expr> SetBlock(Pos p)
    {
        i++;  // {
        auto e = Make(Expr::SetBlock, p);
        // rows turned off: comment lines `@name = e` standing on their own lines before a row or the `}` (D56)
        auto offRows = [&]() {
            const std::string& note = Peek().note;
            for (size_t a = 0; a < note.size();) {
                const size_t b = std::min(note.find('\n', a), note.size());
                const std::string line = note.substr(a, b - a);
                a = b + 1;
                if (line.empty() || line[0] != '@') continue;
                Program prog;
                Diag d;
                if (!ParseProgram("@{ " + line + " };", &prog, &d) || prog.stmts.size() != 1 || !prog.stmts[0].value ||
                    prog.stmts[0].value->kind != Expr::SetBlock || prog.stmts[0].value->sets.size() != 1)
                    continue;  // a comment, not a row
                e->sets.push_back(std::move(prog.stmts[0].value->sets[0]));
                e->setsOff.push_back(1);
            }
        };
        while (true) {
            offRows();
            if (IsOp("}")) break;
            if (!IsOp("@")) {
                Fail("expected '@name = ...' in @{ }, found " + What(Peek()));
                return nullptr;
            }
            i++;
            const Pos target = Peek().pos;
            std::string attr;
            auto lhs = AttrName(&attr);
            if (!lhs) return nullptr;
            if (lhs->kind != Expr::Attr) {
                FailAt(target, "only a whole attribute can be set: @" + attr);
                return nullptr;
            }
            if (!Expect("=")) return nullptr;
            auto v = ParseE();
            if (!v) return nullptr;
            e->sets.emplace_back(attr, std::move(v));
            e->setsOff.push_back(0);
            if (IsOp(";")) i++;
            else if (!IsOp("}")) {
                Fail("expected ';' or '}', found " + What(Peek()));
                return nullptr;
            }
        }
        i++;  // }
        return e;
    }

    std::unique_ptr<Expr> Primary()
    {
        const Token k = Peek();
        if (k.kind == Token::Num) {
            i++;
            return Make(Expr::Num, k.pos, k.text);
        }
        if (k.kind == Token::Str) {
            i++;
            return Make(Expr::Str, k.pos, k.text);
        }
        if (IsOp("@")) {
            i++;
            if (IsOp("{")) return SetBlock(k.pos);
            std::string attr;
            auto e = AttrName(&attr);
            if (e && e->kind == Expr::Attr) e->pos = k.pos;
            return e;
        }
        if (k.kind == Token::Ident) {
            i++;
            if (k.text == "this") return Make(Expr::This, k.pos, k.text);
            if (!IsOp("(")) return Make(Expr::Name, k.pos, k.text);
            i++;
            auto e = Make(Expr::Call, k.pos, k.text);
            if (IsOp(")")) {
                i++;
                return e;
            }
            for (;;) {
                if (Peek().kind == Token::Ident && IsOp(":", 1)) {
                    const std::string name = Peek().text;
                    i += 2;
                    auto v = ParseE();
                    if (!v) return nullptr;
                    e->named.emplace_back(name, std::move(v));
                } else {
                    auto v = ParseE();
                    if (!v) return nullptr;
                    e->args.push_back(std::move(v));
                }
                if (IsOp(",")) {
                    i++;
                    continue;
                }
                if (!Expect(")")) return nullptr;
                return e;
            }
        }
        if (IsOp("(")) {
            i++;
            auto e = ParseE();
            if (!e || !Expect(")")) return nullptr;
            return e;
        }
        Fail("expected a value, found " + What(k));
        return nullptr;
    }

    // ---- statements ----
    // the end of a statement: a missing ';' is reported just after the statement's last token
    bool EndOfStatement()
    {
        if (IsOp(";")) {
            i++;
            return true;
        }
        const Pos p = i > 0 ? t[i - 1].end : Peek().pos;
        return FailAt(p, "expected ';' at the end of the statement, found " + What(Peek()));
    }

    // name = ( ... ) => : the ( at k is closed by a ) followed by =>
    bool IsGroup(size_t k) const
    {
        if (!IsOp("(", k)) return false;
        int depth = 0;
        for (size_t j = i + k; j < t.size(); j++) {
            const Token& x = t[j];
            if (x.kind == Token::End) return false;
            if (x.kind != Token::Op) continue;
            if (x.text == "(") depth++;
            if (x.text == ")" && --depth == 0) return j + 1 < t.size() && t[j + 1].kind == Token::Op && t[j + 1].text == "=>";
        }
        return false;
    }

    bool Statement(Stmt* s)
    {
        s->pos = Peek().pos;
        s->note.swap(t[i].note);
        if (Peek().kind == Token::Ident && Peek().text != "this" && IsOp("=", 1)) {
            s->name = Peek().text;
            i += 2;
            if (IsGroup(0)) {
                s->kind = Stmt::Group;
                i++;  // (
                while (!IsOp(")")) {
                    Param p;
                    p.pos = Peek().pos;
                    if (Peek().kind != Token::Ident) return Fail("expected a parameter's name, found " + What(Peek()));
                    p.name = Peek().text;
                    i++;
                    if (!Expect(":")) return false;
                    p.dflt = ParseE();
                    if (!p.dflt) return false;
                    s->params.push_back(std::move(p));
                    if (IsOp(",")) i++;
                    else if (!IsOp(")")) return Fail("expected ',' or ')', found " + What(Peek()));
                }
                i++;  // )
                if (!Expect("=>")) return false;
            } else {
                s->kind = Stmt::Value;
                if (IsOp("(") && Peek(1).kind == Token::Ident && IsOp(":", 2)) {
                    // name = (x: e, y: e);: a value with several outputs (05, Expression node)
                    s->value = Make(Expr::Tuple, Peek().pos);
                    i++;
                    for (;;) {
                        if (Peek().kind != Token::Ident || !IsOp(":", 1)) return Fail("expected 'name: value', found " + What(Peek()));
                        const std::string name = Peek().text;
                        i += 2;
                        auto v = ParseE();
                        if (!v) return false;
                        s->value->named.emplace_back(name, std::move(v));
                        if (IsOp(",")) {
                            i++;
                            continue;
                        }
                        if (!Expect(")")) return false;
                        break;
                    }
                    return EndOfStatement();
                }
            }
        } else {
            s->kind = Stmt::Body;
        }
        s->value = ParseE();
        return s->value && EndOfStatement();
    }
};

}  // namespace

bool ParseProgram(const std::string& src, Program* out, Diag* err)
{
    Parser p;
    if (!Lex(src, &p.t, err)) return false;
    Program prog;
    while (p.Peek().kind != Token::End) {
        Stmt s;
        if (!p.Statement(&s)) {
            if (err) *err = p.err;
            return false;
        }
        prog.stmts.push_back(std::move(s));
    }
    *out = std::move(prog);
    return true;
}

bool ParseExpr(const std::string& src, std::unique_ptr<Expr>* out, Diag* err)
{
    Parser p;
    if (!Lex(src, &p.t, err)) return false;
    auto e = p.ParseE();
    if (e && p.Peek().kind != Token::End) p.Fail("unexpected " + p.What(p.Peek()) + " after the expression");
    if (!e || p.failed) {
        if (err) *err = p.err;
        return false;
    }
    *out = std::move(e);
    return true;
}

}  // namespace dx5
