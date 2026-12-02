#pragma once

#include <array>
#include <string_view>

class TimeoutPolicy {
    std::array<bool, 3> timedOut_{};
public:
    bool skip(int algorithm) const { return timedOut_[algorithm]; }
    void record(int algorithm, std::string_view status) {
        if (status == "timeout") timedOut_[algorithm] = true;
    }
};
