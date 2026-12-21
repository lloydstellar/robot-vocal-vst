#include "voice/kitten/Kitten.h"

#define ORT_API_MANUAL_INIT
#include <onnxruntime_cxx_api.h>
#undef ORT_API_MANUAL_INIT

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string_view>

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#else
 #include <dlfcn.h>
#endif

namespace rv::kitten
{
    namespace
    {
        /** Renamed, so that LoadLibrary never hands out another plug-in's onnxruntime instead. */
       #if defined (_WIN32)
        constexpr const char* runtimeFile = "rv-onnxruntime.dll";
       #elif defined (__APPLE__)
        constexpr const char* runtimeFile = "librv-onnxruntime.dylib";
       #else
        constexpr const char* runtimeFile = "librv-onnxruntime.so";
       #endif

        /** The version of the runtime's interface we ask for: that of the oldest runtime we ship, 1.23 on macOS. */
        constexpr std::uint32_t apiVersion = 23;

        constexpr const char* noiseDomain = "rv.kitten";
        constexpr int styles = 400, styleSize = 256, speakers = 8;
        constexpr std::size_t cacheSize = 64;

        std::filesystem::path utf8Path (const std::string& s)
        {
            return std::filesystem::path (std::u8string (reinterpret_cast<const char8_t*> (s.data()), s.size()));
        }

        bool readFile (const std::filesystem::path& path, std::string& out)
        {
            std::ifstream in (path, std::ios::binary);
            if (! in)
                return false;
            std::ostringstream bytes;
            bytes << in.rdbuf();
            out = bytes.str();
            return ! out.empty();
        }

        /** The entry point of the runtime library at [path], nullptr if it does not load. The library stays loaded. */
        const OrtApiBase* loadRuntime (const std::filesystem::path& path)
        {
            using GetApiBase = const OrtApiBase* (*)();
           #if defined (_WIN32)
            const auto module = LoadLibraryExW (path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
            if (module == nullptr)
                return nullptr;
            const auto entry = reinterpret_cast<GetApiBase> (reinterpret_cast<void*> (GetProcAddress (module, "OrtGetApiBase")));
           #else
            auto* module = dlopen (path.c_str(), RTLD_NOW | RTLD_LOCAL);
            if (module == nullptr)
                return nullptr;
            const auto entry = reinterpret_cast<GetApiBase> (dlsym (module, "OrtGetApiBase"));
           #endif
            return entry != nullptr ? entry() : nullptr;
        }

        /**
         * Just enough protobuf to move the model's two random nodes into a domain
         * of our own (ModelProto.graph 7 > GraphProto.node 1 > NodeProto.op_type 4
         * and .domain 7, ModelProto.opset_import 8).
         */
        namespace proto
        {
            struct Field
            {
                std::uint64_t number = 0;
                int wire = 0;
                std::size_t begin = 0, payload = 0, end = 0;
            };

            bool varint (std::string_view b, std::size_t& at, std::uint64_t& v)
            {
                v = 0;
                for (int shift = 0; shift < 64 && at < b.size(); shift += 7)
                {
                    const auto byte = static_cast<std::uint8_t> (b[at++]);
                    v |= static_cast<std::uint64_t> (byte & 0x7f) << shift;
                    if ((byte & 0x80) == 0)
                        return true;
                }
                return false;
            }

            void putVarint (std::string& out, std::uint64_t v)
            {
                while (v >= 0x80)
                {
                    out += static_cast<char> ((v & 0x7f) | 0x80);
                    v >>= 7;
                }
                out += static_cast<char> (v);
            }

            void putBytes (std::string& out, std::uint64_t number, std::string_view bytes)
            {
                putVarint (out, number << 3 | 2);
                putVarint (out, bytes.size());
                out += bytes;
            }

            bool next (std::string_view b, std::size_t& at, Field& f)
            {
                f.begin = at;
                std::uint64_t key = 0, length = 0;
                if (! varint (b, at, key))
                    return false;
                f.number = key >> 3;
                f.wire = static_cast<int> (key & 7);
                f.payload = at;
                switch (f.wire)
                {
                    case 0: if (! varint (b, at, length)) return false; break;
                    case 1: at += 8; break;
                    case 5: at += 4; break;
                    case 2: if (! varint (b, at, length)) return false; f.payload = at; at += static_cast<std::size_t> (length); break;
                    default: return false;
                }
                f.end = at;
                return at <= b.size();
            }

            std::string_view payload (std::string_view b, const Field& f) { return b.substr (f.payload, f.end - f.payload); }

            /** [node] with its domain set to ours if it is one of the random nodes. */
            std::string node (std::string_view b, int& moved)
            {
                std::size_t at = 0;
                Field f;
                while (at < b.size() && next (b, at, f))
                    if (f.number == 4 && f.wire == 2)
                    {
                        const auto op = payload (b, f);
                        if (op == "RandomNormalLike" || op == "RandomUniformLike")
                        {
                            std::string out (b);
                            putBytes (out, 7, noiseDomain);
                            ++moved;
                            return out;
                        }
                    }
                return std::string (b);
            }

            std::string graph (std::string_view b, int& moved)
            {
                std::string out;
                out.reserve (b.size() + 64);
                std::size_t at = 0;
                Field f;
                while (at < b.size() && next (b, at, f))
                    if (f.number == 1 && f.wire == 2)
                        putBytes (out, 1, node (payload (b, f), moved));
                    else
                        out += b.substr (f.begin, f.end - f.begin);
                return out;
            }

            /** The model with its random nodes in our domain, empty if it does not parse or has none. */
            std::string patch (std::string_view model)
            {
                std::string out;
                out.reserve (model.size() + 128);
                int moved = 0;
                std::size_t at = 0;
                Field f;
                while (at < model.size())
                {
                    if (! next (model, at, f) || f.end > model.size())
                        return {};
                    if (f.number == 7 && f.wire == 2)
                        putBytes (out, 7, graph (payload (model, f), moved));
                    else
                        out += model.substr (f.begin, f.end - f.begin);
                }
                std::string opset;
                putBytes (opset, 1, noiseDomain);
                putVarint (opset, 2 << 3 | 0);
                putVarint (opset, 1);
                putBytes (out, 8, opset);
                return moved > 0 ? out : std::string {};
            }
        }

        /** splitmix64: small, and the same numbers on every platform (unlike the std distributions). */
        struct Random
        {
            std::uint64_t state;

            std::uint64_t next()
            {
                auto z = (state += 0x9e3779b97f4a7c15ull);
                z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
                z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
                return z ^ (z >> 31);
            }

            /** In (0, 1). */
            double unit() { return (static_cast<double> (next() >> 11) + 0.5) * 0x1.0p-53; }
        };

        /**
         * RandomUniformLike and RandomNormalLike, as the model's vocoder uses them
         * (the starting phases of its harmonics and the noise of its source), but
         * every run draws the same numbers: a line renders the same every time.
         */
        struct NoiseKernel
        {
            bool normal = false;
            float low = 0.0f, high = 1.0f, mean = 0.0f, scale = 1.0f;
            std::uint64_t seed = 0;

            void Compute (OrtKernelContext* context)
            {
                try
                {
                    Ort::KernelContext ctx (context);
                    const auto shape = ctx.GetInput (0).GetTensorTypeAndShapeInfo().GetShape();
                    auto out = ctx.GetOutput (0, shape);
                    auto* y = out.GetTensorMutableData<float>();
                    const auto n = out.GetTensorTypeAndShapeInfo().GetElementCount();
                    Random random { seed };
                    constexpr double tau = 6.283185307179586;
                    for (std::size_t i = 0; i < n; ++i)
                    {
                        if (! normal)
                        {
                            y[i] = static_cast<float> (low + (high - low) * random.unit());
                            continue;
                        }
                        const double r = std::sqrt (-2.0 * std::log (random.unit())), a = tau * random.unit();
                        y[i] = static_cast<float> (mean + scale * r * std::cos (a));
                        if (++i < n)
                            y[i] = static_cast<float> (mean + scale * r * std::sin (a));
                    }
                }
                catch (...)
                {
                }
            }
        };

        template <bool Normal>
        struct NoiseOp : Ort::CustomOpBase<NoiseOp<Normal>, NoiseKernel>
        {
            NoiseOp() { this->version = apiVersion; }

            void* CreateKernel (const OrtApi&, const OrtKernelInfo* info) const
            {
                Ort::ConstKernelInfo kernelInfo (info);
                const auto attribute = [&] (const char* name, float fallback) {
                    try
                    {
                        return kernelInfo.GetAttribute<float> (name);
                    }
                    catch (...)
                    {
                        return fallback;
                    }
                };
                auto* kernel = new NoiseKernel;
                kernel->normal = Normal;
                kernel->low = attribute ("low", 0.0f);
                kernel->high = attribute ("high", 1.0f);
                kernel->mean = attribute ("mean", 0.0f);
                kernel->scale = attribute ("scale", 1.0f);
                kernel->seed = Normal ? 0x6b697474656e4e31ull : 0x6b697474656e5531ull;
                return kernel;
            }

            const char* GetName() const { return Normal ? "RandomNormalLike" : "RandomUniformLike"; }
            size_t GetInputTypeCount() const { return 1; }
            ONNXTensorElementDataType GetInputType (size_t) const { return ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT; }
            size_t GetOutputTypeCount() const { return 1; }
            ONNXTensorElementDataType GetOutputType (size_t) const { return ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT; }
        };

        /** UTF-8 to code points; enough for the symbols of tokens.txt. */
        std::u32string codePoints (std::string_view s)
        {
            std::u32string out;
            for (std::size_t i = 0; i < s.size();)
            {
                const auto c = static_cast<std::uint8_t> (s[i]);
                const int extra = c < 0x80 ? 0 : c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
                char32_t v = extra == 0 ? c : extra == 1 ? (c & 0x1f) : extra == 2 ? (c & 0x0f) : (c & 0x07);
                for (int k = 1; k <= extra && i + static_cast<std::size_t> (k) < s.size(); ++k)
                    v = (v << 6) | (static_cast<std::uint8_t> (s[i + static_cast<std::size_t> (k)]) & 0x3f);
                out += v;
                i += static_cast<std::size_t> (extra) + 1;
            }
            return out;
        }

        /** The loaded model. Made once and never destroyed: tearing down the runtime's threads while the host unloads us can hang. */
        struct Model
        {
            NoiseOp<false> uniform;
            NoiseOp<true> normal;
            std::unique_ptr<Ort::Env> env;
            std::unique_ptr<Ort::CustomOpDomain> domain;
            std::unique_ptr<Ort::Session> session;
            std::vector<float> voices;
            std::map<char32_t, int> tokens;
        };

        struct State
        {
            std::mutex lock;
            std::string folder;
            bool tried = false;
            Model* model = nullptr;
            std::map<std::string, Speech> cache;
            std::deque<std::string> cacheOrder;
        };

        State& state()
        {
            static State s;
            return s;
        }

        Model* create (const std::filesystem::path& folder)
        {
            const auto* base = loadRuntime (folder / runtimeFile);
            if (base == nullptr)
                return nullptr;
            const auto* api = base->GetApi (apiVersion);
            if (api == nullptr)
                return nullptr;
            Ort::InitApi (api);

            std::string model, voices, tokens;
            if (! readFile (folder / "model.int8.onnx", model) || ! readFile (folder / "voices.bin", voices) || ! readFile (folder / "tokens.txt", tokens))
                return nullptr;
            if (voices.size() != sizeof (float) * speakers * styles * styleSize)
                return nullptr;
            const auto patched = proto::patch (model);
            if (patched.empty())
                return nullptr;

            auto m = std::make_unique<Model>();
            m->voices.resize (voices.size() / sizeof (float));
            std::memcpy (m->voices.data(), voices.data(), voices.size());
            std::istringstream lines (tokens);
            for (std::string line; std::getline (lines, line);)
            {
                const auto space = line.rfind (' ');
                if (space == std::string::npos)
                    continue;
                /* the space's own line is " 16" */
                const auto symbol = codePoints (std::string_view (line).substr (0, space));
                if (symbol.size() <= 1)
                    m->tokens[symbol.empty() ? U' ' : symbol[0]] = std::atoi (line.c_str() + space + 1);
            }

            m->env = std::make_unique<Ort::Env> (ORT_LOGGING_LEVEL_ERROR, "Robot Vocal");
            m->domain = std::make_unique<Ort::CustomOpDomain> (noiseDomain);
            m->domain->Add (&m->uniform);
            m->domain->Add (&m->normal);
            Ort::SessionOptions options;
            options.SetIntraOpNumThreads (2);
            options.SetInterOpNumThreads (1);
            options.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_ALL);
            options.AddConfigEntry ("session.intra_op.allow_spinning", "0");
            options.Add (*m->domain);
            m->session = std::make_unique<Ort::Session> (*m->env, patched.data(), patched.size(), options);
            return m.release();
        }

        Model* model()
        {
            auto& s = state();
            std::scoped_lock hold (s.lock);
            if (! s.tried && ! s.folder.empty())
            {
                s.tried = true;
                try
                {
                    s.model = create (utf8Path (s.folder));
                }
                catch (...)
                {
                    s.model = nullptr;
                }
            }
            return s.model;
        }
    }

    void setDataPath (const std::string& folder)
    {
        auto& s = state();
        std::scoped_lock hold (s.lock);
        if (s.model != nullptr || folder == s.folder)
            return;
        s.folder = folder;
        s.tried = false;
    }

    bool ready() { return model() != nullptr; }

    int token (char32_t symbol)
    {
        const auto* m = model();
        if (m == nullptr)
            return -1;
        const auto found = m->tokens.find (symbol);
        return found != m->tokens.end() ? found->second : -1;
    }

    Speech speak (const std::vector<std::int64_t>& tokens, int speaker, int textLength, float speed)
    {
        auto* m = model();
        if (m == nullptr || tokens.empty() || speaker < 0 || speaker >= speakers)
            return {};
        std::string key (reinterpret_cast<const char*> (tokens.data()), tokens.size() * sizeof (std::int64_t));
        key += std::to_string (speaker) + "/" + std::to_string (textLength) + "/" + std::to_string (speed);
        auto& s = state();
        {
            std::scoped_lock hold (s.lock);
            if (const auto found = s.cache.find (key); found != s.cache.end())
                return found->second;
        }

        Speech speech;
        try
        {
            const auto memory = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
            auto ids = tokens;
            const std::array<std::int64_t, 2> idShape { 1, static_cast<std::int64_t> (ids.size()) };
            const auto at = (static_cast<std::size_t> (speaker) * styles + static_cast<std::size_t> (std::clamp (textLength, 0, styles - 1))) * styleSize;
            std::vector<float> style (m->voices.begin() + static_cast<std::ptrdiff_t> (at), m->voices.begin() + static_cast<std::ptrdiff_t> (at + styleSize));
            const std::array<std::int64_t, 2> styleShape { 1, styleSize };
            float rateValue = speed;
            const std::array<std::int64_t, 1> speedShape { 1 };
            std::array<Ort::Value, 3> inputs {
                Ort::Value::CreateTensor<std::int64_t> (memory, ids.data(), ids.size(), idShape.data(), idShape.size()),
                Ort::Value::CreateTensor<float> (memory, style.data(), style.size(), styleShape.data(), styleShape.size()),
                Ort::Value::CreateTensor<float> (memory, &rateValue, 1, speedShape.data(), speedShape.size()),
            };
            const char* inNames[] { "input_ids", "style", "speed" };
            const char* outNames[] { "waveform", "duration" };
            auto outputs = m->session->Run (Ort::RunOptions { nullptr }, inNames, inputs.data(), inputs.size(), outNames, 2);
            const auto* wave = outputs[0].GetTensorData<float>();
            speech.samples.assign (wave, wave + outputs[0].GetTensorTypeAndShapeInfo().GetElementCount());
            const auto* steps = outputs[1].GetTensorData<std::int64_t>();
            const auto count = outputs[1].GetTensorTypeAndShapeInfo().GetElementCount();
            for (std::size_t i = 0; i < count; ++i)
                speech.steps.push_back (static_cast<int> (steps[i]));
        }
        catch (...)
        {
            return {};
        }

        std::scoped_lock hold (s.lock);
        if (s.cache.emplace (key, speech).second)
        {
            s.cacheOrder.push_back (key);
            if (s.cacheOrder.size() > cacheSize)
            {
                s.cache.erase (s.cacheOrder.front());
                s.cacheOrder.pop_front();
            }
        }
        return speech;
    }

    void forget()
    {
        auto& s = state();
        std::scoped_lock hold (s.lock);
        s.cache.clear();
        s.cacheOrder.clear();
    }
}
