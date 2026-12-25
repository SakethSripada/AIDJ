#include "analysis/models/Network.h"

#if SPRITZ_WITH_MODELS

#include <algorithm>
#include <filesystem>
#include <onnxruntime_cxx_api.h>
#include <thread>

namespace spritz::analysis
{
namespace
{
Ort::Env& environment()
{
    static Ort::Env env (ORT_LOGGING_LEVEL_ERROR, "spritz");
    return env;
}

/** Half of what the system reports, which counts hyperthreads and slow cores: with those a network gets
    slower rather than faster, and the music needs some of the computer as well. */
int usualThreads()
{
    return std::clamp ((int) std::thread::hardware_concurrency() / 2, 1, 8);
}
}

struct Network::Impl
{
    Ort::Session session { nullptr };
};

Network::Network (std::unique_ptr<Impl> made) : impl (std::move (made)) {}
Network::Network (Network&&) noexcept = default;
Network& Network::operator= (Network&&) noexcept = default;
Network::~Network() = default;

Result<Network> Network::load (const std::string& file, Options options)
{
    try
    {
        Ort::SessionOptions settings;
        settings.SetIntraOpNumThreads (options.threads > 0 ? options.threads : usualThreads());
        settings.SetInterOpNumThreads (1);
        settings.SetGraphOptimizationLevel (ORT_ENABLE_ALL);
        // Waiting threads would otherwise spin, and take the processor from the audio thread.
        settings.AddConfigEntry ("session.intra_op.allow_spinning", "0");

        auto impl = std::make_unique<Impl>();
        const std::filesystem::path path (std::u8string (file.begin(), file.end()));
        impl->session = Ort::Session (environment(), path.c_str(), settings);
        return Network (std::move (impl));
    }
    catch (const std::exception& problem)
    {
        return Error { "The model " + file + " can't be loaded: " + problem.what() };
    }
}

Result<std::vector<Tensor>> Network::run (std::initializer_list<Input> inputs, std::initializer_list<const char*> outputs)
{
    try
    {
        const auto memory = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
        std::vector<const char*> names;
        std::vector<Ort::Value> values;

        for (const auto& input : inputs)
        {
            names.push_back (input.name);
            // The runtime only reads its inputs, but its interface has no const.
            values.push_back (Ort::Value::CreateTensor<float> (memory, const_cast<float*> (input.values.data()), input.values.size(),
                                                               std::data (input.shape), input.shape.size()));
        }

        const auto found = impl->session.Run (Ort::RunOptions {}, names.data(), values.data(), values.size(),
                                              std::data (outputs), outputs.size());
        std::vector<Tensor> result;

        for (const auto& value : found)
        {
            const auto info = value.GetTensorTypeAndShapeInfo();
            const float* const data = value.GetTensorData<float>();
            result.push_back ({ info.GetShape(), std::vector<float> (data, data + info.GetElementCount()) });
        }

        return result;
    }
    catch (const std::exception& problem)
    {
        return Error { std::string ("The network can't be run: ") + problem.what() };
    }
}
}

#else

namespace spritz::analysis
{
struct Network::Impl {};

Network::Network (std::unique_ptr<Impl> made) : impl (std::move (made)) {}
Network::Network (Network&&) noexcept = default;
Network& Network::operator= (Network&&) noexcept = default;
Network::~Network() = default;

Result<Network> Network::load (const std::string&, Options)
{
    return Error { "This build of Spritz DJ has no neural networks, because ONNX Runtime doesn't exist for this processor." };
}

Result<std::vector<Tensor>> Network::run (std::initializer_list<Input>, std::initializer_list<const char*>)
{
    return Error { "This build of Spritz DJ has no neural networks." };
}
}

#endif
