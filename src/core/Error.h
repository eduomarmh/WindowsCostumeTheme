#pragma once

#include "core/Win.h"

#include <stdexcept>

namespace costume {

class HResultError : public std::runtime_error {
public:
    HResultError(HRESULT code, const char* operation)
        : std::runtime_error(operation), code_(code) {}

    HRESULT Code() const noexcept { return code_; }

private:
    HRESULT code_;
};

inline void ThrowIfFailed(HRESULT result, const char* operation) {
    if (FAILED(result)) {
        throw HResultError(result, operation);
    }
}

}  // namespace costume
