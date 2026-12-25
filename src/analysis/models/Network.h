#pragma once

#include "base/Result.h"
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace spritz::analysis
{
/** Numbers in rows, columns and so on, the last dimension being the densest. */
struct Tensor
{
    std::vector<std::int64_t> shape;
    std::vector<float> values;
};

/** A neural network from an ONNX file. One thread at a time. */
class Network
{
public:
    struct Options
    {
        int threads = 0;                        // 0: as many as the computer has fast cores for
    };

    struct Input
    {
        const char* name;
        std::initializer_list<std::int64_t> shape;
        std::span<const float> values;
    };

    static Result<Network> load (const std::string& file, Options);
    static Result<Network> load (const std::string& file)       { return load (file, Options {}); }

    Network (Network&&) noexcept;
    Network& operator= (Network&&) noexcept;
    ~Network();

    /** The outputs in the order of their names. The inputs are not copied. */
    Result<std::vector<Tensor>> run (std::initializer_list<Input>, std::initializer_list<const char*> outputs);

private:
    struct Impl;
    explicit Network (std::unique_ptr<Impl>);
    std::unique_ptr<Impl> impl;
};
}
