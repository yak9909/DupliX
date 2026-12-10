#include <string>

#include "dxg6/lang_ast.h"
#include "test.h"

using namespace dx5;

namespace {

bool Is(const Expr* e, Expr::Kind k, const char* text)
{
    return e && e->kind == k && e->text == text;
}

// Parses a program of one body statement and returns its expression (null on failure).
const Expr* Body(const char* src, Program* prog)
{
    Diag d;
    if (!ParseProgram(src, prog, &d)) {
        std::printf("  parse error at %d:%d: %s\n", d.pos.line, d.pos.col, d.msg.c_str());
        return nullptr;
    }
    if (prog->stmts.size() != 1 || prog->stmts[0].kind != Stmt::Body) return nullptr;
    return prog->stmts[0].value.get();
}

}  // namespace

TEST(parse_statements_end_with_semicolon)
{
    Program prog;
    Diag d;
    const bool ok = ParseProgram("ring = (count: 6) => circle(count: count);\ntilt = @index * 15;\nring(count: 3) |> grid();", &prog, &d);
    CHECK(ok);
    CHECK(prog.stmts.size() == 3);
    if (!ok || prog.stmts.size() != 3) return;
    const Stmt& ring = prog.stmts[0];
    CHECK(ring.kind == Stmt::Group && ring.name == "ring");
    CHECK(ring.params.size() == 1);
    if (ring.params.size() == 1) {
        CHECK(ring.params[0].name == "count");
        CHECK(Is(ring.params[0].dflt.get(), Expr::Num, "6"));
    }
    CHECK(Is(ring.value.get(), Expr::Call, "circle"));
    CHECK(prog.stmts[1].kind == Stmt::Value && prog.stmts[1].name == "tilt");
    CHECK(Is(prog.stmts[1].value.get(), Expr::Binary, "*"));
    CHECK(prog.stmts[2].kind == Stmt::Body);
    const Expr* body = prog.stmts[2].value.get();
    CHECK(Is(body, Expr::Call, "grid"));
    CHECK(body && body->named.size() == 1);
    if (Is(body, Expr::Call, "grid") && body->named.size() == 1) {
        CHECK(body->named[0].first == "|>");
        CHECK(Is(body->named[0].second.get(), Expr::Call, "ring"));
    }
    // `x = (a + b) * 2;` is a value, `() => ...` a group with no parameters, `a == b;` the body
    CHECK(ParseProgram("x = (a + b) * 2;\nh = () => points();\na == b;", &prog, &d));
    CHECK(prog.stmts.size() == 3);
    if (prog.stmts.size() == 3) {
        CHECK(prog.stmts[0].kind == Stmt::Value && Is(prog.stmts[0].value.get(), Expr::Binary, "*"));
        CHECK(prog.stmts[1].kind == Stmt::Group && prog.stmts[1].params.empty());
        CHECK(prog.stmts[2].kind == Stmt::Body && Is(prog.stmts[2].value.get(), Expr::Binary, "=="));
    }
}

TEST(parse_missing_semicolon_is_error)
{
    Program prog;
    Diag d;
    CHECK(!ParseProgram("a = 1\nb = 2;", &prog, &d));
    CHECK(d.pos.line == 1);
    CHECK(!ParseProgram("a = 1;\nb = 2", &prog, &d));
    CHECK(d.pos.line == 2);
}

TEST(parse_attr_forms)
{
    Program prog;
    const Expr* e = Body("@index.0;", &prog);
    CHECK(Is(e, Expr::Attr, "index.0"));
    e = Body("@parent.parent.ix;", &prog);
    CHECK(Is(e, Expr::Attr, "parent.parent.ix"));
    e = Body("@world.position;", &prog);
    CHECK(Is(e, Expr::Attr, "world.position"));
    e = Body("@position.x;", &prog);
    CHECK(Is(e, Expr::Member, "x"));
    CHECK(e && e->args.size() == 1);
    if (Is(e, Expr::Member, "x") && e->args.size() == 1) CHECK(Is(e->args[0].get(), Expr::Attr, "position"));
    e = Body("@world.position.y;", &prog);
    CHECK(Is(e, Expr::Member, "y"));
    CHECK(e && e->args.size() == 1);
    if (Is(e, Expr::Member, "y") && e->args.size() == 1) CHECK(Is(e->args[0].get(), Expr::Attr, "world.position"));
    // a range of attributes: `..` is not read into the name
    e = Body("@index.0..@index;", &prog);
    CHECK(e && e->kind == Expr::Range && e->args.size() == 2);
    if (e && e->kind == Expr::Range && e->args.size() == 2) {
        CHECK(Is(e->args[0].get(), Expr::Attr, "index.0"));
        CHECK(Is(e->args[1].get(), Expr::Attr, "index"));
    }
}

TEST(parse_set_block)
{
    Program prog;
    const Expr* e = Body("@{ @x = @y; @y = @x };", &prog);
    CHECK(e && e->kind == Expr::SetBlock);
    if (!e || e->kind != Expr::SetBlock) return;
    CHECK(e->sets.size() == 2);
    if (e->sets.size() == 2) {
        CHECK(e->sets[0].first == "x" && Is(e->sets[0].second.get(), Expr::Attr, "y"));
        CHECK(e->sets[1].first == "y" && Is(e->sets[1].second.get(), Expr::Attr, "x"));
    }
    e = Body("@{ @x = 1; };", &prog);
    CHECK(e && e->kind == Expr::SetBlock && e->sets.size() == 1);
    // `a |> @{ ... }` (05's example)
    e = Body("points() |> @{ @y = @y + 1 };", &prog);
    CHECK(e && e->kind == Expr::SetBlock && e->named.size() == 1 && e->sets.size() == 1);
    if (e && e->named.size() == 1) CHECK(e->named[0].first == "|>" && Is(e->named[0].second.get(), Expr::Call, "points"));
}

TEST(parse_layer_index_and_this)
{
    Program prog;
    const Expr* e = Body("layer[0] |> merge(ident, this);", &prog);
    CHECK(Is(e, Expr::Call, "merge"));
    if (!Is(e, Expr::Call, "merge")) return;
    CHECK(e->named.size() == 1);
    if (e->named.size() == 1) {
        CHECK(e->named[0].first == "|>");
        const Expr* ix = e->named[0].second.get();
        CHECK(ix && ix->kind == Expr::Index && ix->args.size() == 2);
        if (ix && ix->kind == Expr::Index && ix->args.size() == 2) {
            CHECK(Is(ix->args[0].get(), Expr::Name, "layer"));
            CHECK(Is(ix->args[1].get(), Expr::Num, "0"));
        }
    }
    CHECK(e->args.size() == 2);
    if (e->args.size() == 2) {
        CHECK(Is(e->args[0].get(), Expr::Name, "ident"));
        CHECK(e->args[1] && e->args[1]->kind == Expr::This);
    }
}

TEST(parse_range_and_named_first)
{
    Program prog;
    const Expr* e = Body("flatten(levels: 2..3);", &prog);
    CHECK(Is(e, Expr::Call, "flatten"));
    CHECK(e && e->named.size() == 1);
    if (Is(e, Expr::Call, "flatten") && e->named.size() == 1) {
        CHECK(e->named[0].first == "levels");
        const Expr* r = e->named[0].second.get();
        CHECK(r && r->kind == Expr::Range && r->args.size() == 2);
        if (r && r->args.size() == 2) {
            CHECK(Is(r->args[0].get(), Expr::Num, "2"));
            CHECK(Is(r->args[1].get(), Expr::Num, "3"));
        }
    }
    e = Body("map(level: 2, rotate());", &prog);
    CHECK(Is(e, Expr::Call, "map"));
    if (!Is(e, Expr::Call, "map")) return;
    CHECK(e->named.size() == 1 && e->named[0].first == "level" && Is(e->named[0].second.get(), Expr::Num, "2"));
    CHECK(e->args.size() == 1 && Is(e->args[0].get(), Expr::Call, "rotate"));
}

TEST(parse_precedence)
{
    Program prog;
    // `..` binds looser than + -, tighter than comparisons; ** is right associative; ?: below ||; |> lowest
    const Expr* e = Body("1 + 2..3 * 4;", &prog);
    CHECK(e && e->kind == Expr::Range);
    if (e && e->kind == Expr::Range && e->args.size() == 2) {
        CHECK(Is(e->args[0].get(), Expr::Binary, "+"));
        CHECK(Is(e->args[1].get(), Expr::Binary, "*"));
    }
    e = Body("2 ** 3 ** 2;", &prog);
    CHECK(Is(e, Expr::Binary, "**"));
    if (Is(e, Expr::Binary, "**")) CHECK(Is(e->args[1].get(), Expr::Binary, "**"));
    e = Body("-2 ** 2;", &prog);
    CHECK(Is(e, Expr::Unary, "-"));
    e = Body("a || b ? c : d;", &prog);
    CHECK(e && e->kind == Expr::Cond);
    if (e && e->kind == Expr::Cond) CHECK(Is(e->args[0].get(), Expr::Binary, "||"));
    e = Body("a ? b : c |> f();", &prog);
    CHECK(Is(e, Expr::Call, "f"));
    e = Body("1.5e2 + .5;", &prog);
    CHECK(Is(e, Expr::Binary, "+"));
    if (Is(e, Expr::Binary, "+")) {
        CHECK(Is(e->args[0].get(), Expr::Num, "1.5e2"));
        CHECK(Is(e->args[1].get(), Expr::Num, ".5"));
    }
}

TEST(parse_notes_attach_to_statement)
{
    Program prog;
    Diag d;
    CHECK(ParseProgram("// ring\nring = () => circle();\n1;", &prog, &d));
    CHECK(prog.stmts.size() == 2);
    if (prog.stmts.size() != 2) return;
    CHECK(prog.stmts[0].kind == Stmt::Group && prog.stmts[0].note == "ring");
    CHECK(prog.stmts[1].note.empty());
    // consecutive comments join; /* */ is a comment too; a note before a `|>` line goes to that call
    CHECK(ParseProgram("// a\n/* b */\nx = 1;\npoints()\n  // c\n  |> grid();", &prog, &d));
    CHECK(prog.stmts.size() == 2);
    if (prog.stmts.size() != 2) return;
    CHECK(prog.stmts[0].note == "a\nb");
    CHECK(Is(prog.stmts[1].value.get(), Expr::Call, "grid"));
    if (prog.stmts[1].value) CHECK(prog.stmts[1].value->note == "c");
}

TEST(parse_spec_examples)
{
    Program prog;
    Diag d;
    // docs/design/DupliX2/05-code.md, 「書き方」 and 「グループ」
    CHECK(ParseProgram("// 格子の各点に小さな輪\n"
                       "ring = (count: 6) => circle(count: count, radius: 20);\n"
                       "tilt = @index * 15;\n\n"
                       "ring(count: i1)\n"
                       "  |> grid(count_x: i1, count_y: i1, spacing_x: m2, spacing_y: m2)\n"
                       "  |> map(rotate(z: tilt))\n"
                       "  |> @{ @y = @y + sin(time * 2 + @index * 0.4) * 10 };\n",
                       &prog, &d));
    CHECK(prog.stmts.size() == 3);
    if (prog.stmts.size() == 3) {
        CHECK(prog.stmts[0].note == "格子の各点に小さな輪");
        CHECK(prog.stmts[2].value && prog.stmts[2].value->kind == Expr::SetBlock);
    }
    CHECK(ParseProgram("ring = (count: 6, radius: 20) => circle(count: count, radius: radius) |> rotate(z: 15);\n"
                       "h = () => points(5) |> random_rotate(seed: 4821);\n\n"
                       "merge(\n    h() |> grid(count_x: 3),\n    h() |> line(count: 4),\n    ring(count: i1)\n);\n",
                       &prog, &d));
    CHECK(prog.stmts.size() == 3);
    if (prog.stmts.size() == 3) {
        CHECK(prog.stmts[0].params.size() == 2);
        CHECK(Is(prog.stmts[2].value.get(), Expr::Call, "merge") && prog.stmts[2].value->args.size() == 3);
    }
}

TEST(parse_tuple_value)
{
    Program prog;
    Diag d;
    CHECK(ParseProgram("p = (x: @index, y: 2);\n1;", &prog, &d));
    CHECK(prog.stmts.size() == 2);
    if (prog.stmts.size() != 2) return;
    const Stmt& p = prog.stmts[0];
    CHECK(p.kind == Stmt::Value && p.name == "p");
    const Expr* e = p.value.get();
    CHECK(e && e->kind == Expr::Tuple && e->named.size() == 2);
    if (e && e->kind == Expr::Tuple && e->named.size() == 2) {
        CHECK(e->named[0].first == "x" && Is(e->named[0].second.get(), Expr::Attr, "index"));
        CHECK(e->named[1].first == "y" && Is(e->named[1].second.get(), Expr::Num, "2"));
    }
    // one output and no `=>`: still a value, not a group
    CHECK(ParseProgram("p = (x: 1);", &prog, &d));
    CHECK(prog.stmts.size() == 1);
    if (prog.stmts.size() == 1) {
        CHECK(prog.stmts[0].kind == Stmt::Value);
        CHECK(prog.stmts[0].value && prog.stmts[0].value->kind == Expr::Tuple && prog.stmts[0].value->named.size() == 1);
    }
    // with `=>` it is a group
    CHECK(ParseProgram("p = (x: 1) => points();", &prog, &d));
    CHECK(prog.stmts.size() == 1 && prog.stmts[0].kind == Stmt::Group);
}

TEST(parse_note_before_pipe_line)
{
    Program prog;
    Diag d;
    CHECK(ParseProgram("grid()\n  // spin\n  |> rotate();", &prog, &d));
    CHECK(prog.stmts.size() == 1);
    if (prog.stmts.size() != 1) return;
    const Expr* e = prog.stmts[0].value.get();
    CHECK(Is(e, Expr::Call, "rotate"));
    if (e) CHECK(e->note == "spin");
    CHECK(prog.stmts[0].note.empty());
}

TEST(parse_expr_alone)
{
    std::unique_ptr<Expr> e;
    Diag d;
    CHECK(ParseExpr("sin(time * 2) * 10", &e, &d));
    CHECK(Is(e.get(), Expr::Binary, "*"));
    CHECK(!ParseExpr("1 2", &e, &d));
}
