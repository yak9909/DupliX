// DupliX 2 (design 05 "往復の決まり"): two graphs are the same when they write the same code. The fixed form leaves
// out positions and ids, folds value nodes into the formulas of the inputs they feed, writes an operation used in two
// places as a value statement, and keeps the types, wires, seeds, values, formulas, groups and fan marks.
#include "dxg6/lang.h"

namespace dx5 {

bool SameGraph(const Graph& a, const Graph& b, std::string* why)
{
    const std::string ca = GraphToCode(a), cb = GraphToCode(b);
    if (ca == cb) {
        if (why) why->clear();
        return true;
    }
    if (why) {
        size_t at = 0, line = 1;
        while (at < ca.size() && at < cb.size() && ca[at] == cb[at]) {
            if (ca[at] == '\n') line++;
            at++;
        }
        auto lineOf = [&](const std::string& s) {
            const size_t begin = s.rfind('\n', at ? at - 1 : 0);
            const size_t start = begin == std::string::npos || at == 0 ? 0 : begin + 1;
            const size_t end = s.find('\n', at);
            return s.substr(start, end == std::string::npos ? std::string::npos : end - start);
        };
        *why = "line " + std::to_string(line) + ": " + lineOf(ca) + " / " + lineOf(cb);
    }
    return false;
}

}  // namespace dx5
