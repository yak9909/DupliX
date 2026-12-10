// Plan E: helpers for tests that write their graphs as code (Task 4; Run and TestCtx come with evaluation, Task 6).
#pragma once

#include <string>
#include <vector>

#include "dxg6/eval.h"
#include "dxg6/graph.h"

// All layers set, macros 0, time 0, seed 0.
dx5::EvalContext TestCtx();
// The elements `code` draws (read, then evaluated). `warnings`: the problems.
std::vector<dxg::Element> Run(const std::string& code, const dx5::EvalContext& ctx = TestCtx(),
                              std::vector<std::string>* warnings = nullptr);

// The graph of `code` (read with an empty previous graph). On failure prints the errors, fails a CHECK and returns an
// empty graph.
dx5::Graph Read(const std::string& code);
// The first error's message for `code` ("" when it reads).
std::string ReadError(const std::string& code);
