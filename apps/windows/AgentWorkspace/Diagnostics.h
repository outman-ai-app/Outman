#pragma once
#include <ostream>
#include <winrt/base.h>

// Exception messages may contain request data. Log only a fixed stage and error code.
inline void writeDiagnostic(std::ostream &out, const char *stage, winrt::hresult code)
{
    out << stage;
    if (code.value)
        out << " HRESULT=0x" << std::hex << static_cast<unsigned>(code.value);
    out << '\n';
}
