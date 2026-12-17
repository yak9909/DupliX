// DupliX 2 (Plan E): the code's syntax tree (docs/design/DupliX2/05-code.md). A program is statements ending in `;`:
// groups `name = (param: default, ...) => expr;`, values `name = expr;`, and the body (one expression).
#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace dx5 {

struct Pos {
    int line = 1, col = 1;
};
struct Diag {
    Pos pos;
    std::string msg;
};

struct Expr {
    enum Kind { Num, Name, Attr, Member, Index, Call, Unary, Binary, Cond, SetBlock, Range, This, Tuple, Str };
    Kind kind = Num;
    Pos pos;
    // Num: the number as written; Str: the string without its quotes (a table); Name: the name; Attr: the attribute after `@` (position, index.0, parent.ix,
    // world.position); Member: the member's name; Call: the function's name; Unary / Binary: the operator
    std::string text;
    // Member: [base]; Index: [base, k]; Unary: [a]; Binary: [a, b]; Cond: [c, a, b]; Range: [k1, k2];
    // Call: the positional arguments
    std::vector<std::unique_ptr<Expr>> args;
    // Call / SetBlock: the named arguments, in order. `a |> f(...)` puts a first as the named argument "|>".
    // Tuple: a value statement's outputs `name = (x: e, y: e);`, in order
    std::vector<std::pair<std::string, std::unique_ptr<Expr>>> named;
    // SetBlock: `@{ @x = e; @y = e }` as (attribute, expression), in order
    std::vector<std::pair<std::string, std::unique_ptr<Expr>>> sets;
    std::vector<char> setsOff;  // SetBlock: per set, a row turned off (written `// @y = e` inside the block: D56)
    std::string note;  // the right of a `|>`: the comment written before that `|>` line
};

struct Param {
    std::string name;
    std::unique_ptr<Expr> dflt;
    Pos pos;
};

struct Stmt {
    enum Kind { Group, Value, Body };
    Kind kind = Body;
    std::string name;            // Group / Value
    std::vector<Param> params;   // Group
    std::unique_ptr<Expr> value;
    std::string note;            // the comments immediately before the statement
    Pos pos;
};

struct Program {
    std::vector<Stmt> stmts;
};

bool ParseProgram(const std::string& src, Program* out, Diag* err);
bool ParseExpr(const std::string& src, std::unique_ptr<Expr>* out, Diag* err);

// ---- the lexer (dx6_lex.cpp) ----
struct Token {
    enum Kind { Num, Ident, Op, End, Str };  // Str: the text between the quotes
    Kind kind = End;
    std::string text;  // after `@`, the dotted name is one Ident ("position.x", "index.0")
    Pos pos;
    Pos end;           // just after the token
    std::string note;  // on the first token after a run of comments standing on their own lines
};
// Newlines are spaces. `//` and `/* */` are comments; those on their own lines become the next token's note.
bool Lex(const std::string& src, std::vector<Token>* out, Diag* err);

}  // namespace dx5
