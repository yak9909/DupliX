// Plan E: helpers for tests that write their graphs as code (Task 4; Run and TestCtx come with evaluation, Task 6).
#pragma once

#include <string>

#include "dxg6/graph.h"

// The graph of `code` (read with an empty previous graph). On failure prints the errors, fails a CHECK and returns an
// empty graph.
dx5::Graph Read(const std::string& code);
// The first error's message for `code` ("" when it reads).
std::string ReadError(const std::string& code);
