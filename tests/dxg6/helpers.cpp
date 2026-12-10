// Plan E: helpers for tests that write their graphs as code.
#include "helpers.h"

#include <vector>

#include "dxg6/lang.h"
#include "test.h"

using namespace dx5;

Graph Read(const std::string& code)
{
    Graph out;
    std::vector<Diag> errors, notes;
    const bool ok = CodeToGraph(code, Graph(), &out, &errors, &notes);
    if (!ok)
        for (const Diag& d : errors) std::printf("  read error at %d:%d: %s\n", d.pos.line, d.pos.col, d.msg.c_str());
    CHECK(ok);
    return ok ? out : Graph();
}

std::string ReadError(const std::string& code)
{
    Graph out;
    std::vector<Diag> errors, notes;
    if (CodeToGraph(code, Graph(), &out, &errors, &notes)) return "";
    return errors.empty() ? std::string("(no message)") : errors[0].msg;
}
