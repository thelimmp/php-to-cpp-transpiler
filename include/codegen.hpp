#pragma once

#include "ast.hpp"

#include <string>

namespace php2cpp {

struct CodegenOptions {
    bool useNamespaceStd = true;
    bool strictPhpEcho = false;
};

class CppCodegen {
public:
    std::string generate(const Program& program, const CodegenOptions& opts = {});
};

} // namespace php2cpp
