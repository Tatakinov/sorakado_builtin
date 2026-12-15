#if defined(_WIN32) || defined(WIN32)
#define NOMINMAX
#endif // WIN32

#include "image_cache.h"
#include "os_preprocess.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#include <SDL3_image/SDL_image.h>

#if defined(ENABLE_SUPER_RESOLUTION)
#if defined(USE_ONNX)
#include <onnxruntime_cxx_api.h>
#elif defined(USE_LITERT)
#include <absl/cleanup/cleanup.h>
#include <litert/c/internal/litert_logging.h>
#include <litert/cc/litert_compiled_model.h>
#include <litert/cc/litert_environment.h>
#endif // USE_ONNX / USE_LITERT
#endif // ENABLE_SUPER_RESOLUTION

#include "logger.h"

namespace sorakado {
    Region merge(const Region &a, const Region &b) {
        Region ret;
        ret.reserve(a.size() + b.size());
        Region::size_type a_i = 0, b_i = 0;
        while (a_i < a.size() && b_i < b.size()) {
            auto comp = a[a_i].y <=> b[b_i].y;
            assert(a[a_i].len > 0);
            assert(b[b_i].len > 0);
            if (comp < 0) {
                ret.push_back(a[a_i++]);
                continue;
            }
            else if (comp > 0) {
                ret.push_back(b[b_i++]);
                continue;
            }
            comp = a[a_i].x <=> b[b_i].x;
            if (ret.size() == 0 || ret.back().y < a[a_i].y || ret.back().x + ret.back().len < (std::min)(a[a_i].x, b[b_i].x)) {
                if (comp < 0) {
                    ret.push_back(a[a_i++]);
                    continue;
                }
                else if (comp > 0) {
                    ret.push_back(b[b_i++]);
                    continue;
                }
                if (a[a_i].len < b[b_i].len) {
                    ret.push_back(b[b_i++]);
                    a_i++;
                    continue;
                }
                else {
                    ret.push_back(a[a_i++]);
                    b_i++;
                    continue;
                }
            }
            else {
                auto &last = ret.back();
                if (comp < 0) {
                    last.len = (std::max)(last.x + last.len, a[a_i].x + a[a_i].len) - last.x;
                    a_i++;
                    continue;
                }
                else if (comp > 0) {
                    last.len = (std::max)(last.x + last.len, b[b_i].x + b[b_i].len) - last.x;
                    b_i++;
                    continue;
                }
                if (a[a_i].len < b[b_i].len) {
                    last.len = (std::max)(last.x + last.len, b[b_i].x + b[b_i].len) - last.x;
                    b_i++;
                    a_i++;
                    continue;
                }
                else {
                    last.len = (std::max)(last.x + last.len, a[a_i].x + a[a_i].len) - last.x;
                    a_i++;
                    b_i++;
                    continue;
                }
            }
        }
        for (;a_i < a.size(); a_i++) {
            ret.push_back(a[a_i]);
        }
        for (;b_i < b.size(); b_i++) {
            ret.push_back(b[b_i]);
        }
        return ret;
    }

    Region translate(const Region &r, int x, int y) {
        Region ret;
        ret.reserve(r.size());
        for (auto &v : r) {
            assert(v.len > 0);
            ret.push_back({v.x + x, v.y + y, v.len});
        }
        return ret;
    }

    Region subtract(const Region &r, int x, int y, int w, int h) {
        Region ret;
        ret.reserve(r.size());
        for (auto v : r) {
            if (v.y >= y && v.y < y + h) {
                continue;
            }
            if (v.x >= x && v.x < x + w) {
                v.len -= x + w - v.x;
                v.x = x + w;
            }
            if (v.len <= 0) {
                continue;
            }
            if (v.x + v.len >= x && v.x + v.len < x + w) {
                v.len = x - v.x;
            }
            if (v.len <= 0) {
                continue;
            }
            ret.push_back({v.x, v.y, v.len});
        }
        return ret;
    }

    ImageInfo::ImageInfo(const std::vector<unsigned char> &data, int width, int height, bool is_upconverted, Region region) : data_(data), width_(width), height_(height), is_upconverted_(is_upconverted) {
        if (!region.empty() > 0) {
            region_ = region;
            return;
        }
        int x_begin = -1;
        for (int y = 0; y < height_; y++) {
            for (int x = 0; x < width_; x++) {
                if (data[4 * (y * width_ + x) + 3]) {
                    if (x_begin == -1) {
                        x_begin = x;
                    }
                }
                else {
                    if (x_begin != -1) {
                        region_.push_back({x_begin, y, x - x_begin});
                        x_begin = -1;
                    }
                }
            }
            if (x_begin != -1) {
                region_.push_back({x_begin, y, width_ - x_begin});
                x_begin = -1;
            }
        }
    }

    ImageCache::ImageCache(const std::filesystem::path &sorakado_dir, const std::filesystem::path &exe_dir, bool use_self_alpha)
        : alive_(true), use_self_alpha_(use_self_alpha), scale_(100), sorakado_dir_(sorakado_dir), is_super_resolution_running_(false) {
#if ENABLE_SUPER_RESOLUTION
        th_ = std::make_unique<std::thread>([&](const std::filesystem::path dir) {
            {
                std::unique_lock<std::mutex> lock(mutex_);
                is_super_resolution_running_ = true;
            }
            asyncUpconvert(dir);
            {
                std::unique_lock<std::mutex> lock(mutex_);
                is_super_resolution_running_ = false;
                while (!queue_.empty()) {
                    auto p = queue_.front();
                    queue_.pop();
                    if (cache_.contains(p)) {
                        const auto &img = cache_.at(p);
                        cache_[p] = std::make_shared<ImageInfo>(img->get(), img->width(), img->height(), true);
                    }
                }
            }
        }, exe_dir);
#endif // ENABLE_SUPER_RESOLUTION
    }

    ImageCache::~ImageCache() {
        alive_ = false;
        if (th_) {
            {
                std::unique_lock<std::mutex> lock(mutex_);
                queue_.push({"", std::nullopt, false});
                cond_.notify_one();
            }
            th_->join();
        }
    }

    int ImageCache::asyncUpconvert(const std::filesystem::path &exe_dir) {
#if defined(USE_ONNX)
        try {
#endif // USE_ONNX
#if defined(USE_ONNX)
            std::filesystem::path model_path = exe_dir / "model.onnx";
            if (getenv("NINIXW_MODEL_PATH") != nullptr) {
                std::string p = getenv("NINIXW_MODEL_PATH");
                model_path = p;
                model_path /= "model.onnx";
            }
            Ort::Env env;
            Ort::SessionOptions session_options;
            session_options.SetIntraOpNumThreads(1);
#if defined(IS_WINDOWS)
            Ort::Session session = {env, model_path.wstring().c_str(), session_options};
#else
            Ort::Session session = {env, model_path.string().c_str(), session_options};
#endif // Windows
#elif defined(USE_LITERT)
            std::filesystem::path model_path = exe_dir / "model.tflite";
            if (getenv("NINIXW_MODEL_PATH") != nullptr) {
                std::string p = getenv("NINIXW_MODEL_PATH");
                model_path = p;
                model_path /= "model.tflite";
            }
            litert::EnvironmentOptions options({{
                    litert::EnvironmentOptions::Tag::kMinLoggerSeverity,
                    static_cast<int64_t>(LITERT_SILENT),
                    }});
            LITERT_ASSIGN_OR_RETURN(auto env, litert::Environment::Create(options));
            LITERT_ASSIGN_OR_RETURN(auto model, litert::CompiledModel::Create(env, model_path.string(), litert::HwAccelerators::kCpu));
#endif // USE_ONNX / USE_LITERT
            while (true) {
                ImagePath p;
                int scale;
                std::vector<unsigned char> alpha;
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    cond_.wait(lock, [&]() { return !queue_.empty(); });
                    p = queue_.front();
                    if (p.path == "") {
                        return 0;
                    }
                    queue_.pop();
                    scale = scale_;
                    if (!cache_.contains(p)) {
                        continue;
                    }
                    auto info = cache_.at(p);
                    alpha = info->get();
                }
                int num_resize = std::ceil(std::log2(scale_ / 100.0));
                auto info = cache_orig_.at(p);
                int w = info->width();
                int h = info->height();
                std::vector<unsigned char> src;
                std::vector<unsigned char> dest = info->get();
                for (int i = 0; i < num_resize; i++, w <<= 1, h <<= 1) {
                    src = dest;
                    dest.resize(src.size() * 4);
                    std::vector<float> input;
                    input.resize(src.size());
                    std::vector<float> output;
                    output.resize(dest.size());
                    for (int i = 0; i < w * h; i++) {
                        for (int c = 0; c < 3; c++) {
                            input[c * w * h + i] = src[4 * i + c] / 255.0;
                        }
                    }
#if defined(USE_ONNX)
                    std::array<int64_t, 4> input_shape = {3, 1, h, w};
                    std::array<int64_t, 4> output_shape = {3, 1, 2 * h, 2 * w};
                    auto mem_info = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);
                    Ort::Value input_tensor = Ort::Value::CreateTensor<float>(mem_info, input.data(), input.size(), input_shape.data(), input_shape.size());
                    Ort::Value output_tensor = Ort::Value::CreateTensor<float>(mem_info, output.data(), output.size(), output_shape.data(), output_shape.size());
                    const char *input_names[] = {"input"};
                    const char *output_names[] = {"output"};
                    Ort::RunOptions run_options;
                    try {
                        session.Run(run_options, input_names, &input_tensor, 1, output_names, &output_tensor, 1);
                    }
                    catch (Ort::Exception &e) {
                        {
                            std::unique_lock<std::mutex> lock(mutex_);
                            if (cache_.contains(p)) {
                                const auto &img = cache_.at(p);
                                cache_[p] = std::make_shared<ImageInfo>(img->get(), img->width(), img->height(), true);
                            }
                        }
                        LOG(e.what());
                        return 1;
                    }
#elif defined(USE_LITERT)
                    bool complete = false;
                    auto cleanup = absl::MakeCleanup([&]() {
                        if (!complete) {
                            std::unique_lock<std::mutex> lock(mutex_);
                            const auto &img = cache_.at(p);
                            cache_[p] = std::make_shared<ImageInfo>(img->get(), img->width(), img->height(), true);
                        }
                    });
                    LITERT_RETURN_IF_ERROR(model.ResizeInputTensor(0, {3, h, w, 1}));

                    LITERT_ASSIGN_OR_RETURN(auto input_buffers, model.CreateInputBuffers());
                    LITERT_ASSIGN_OR_RETURN(auto output_buffers, model.CreateOutputBuffers());
                    input_buffers[0].Write<float>(absl::MakeConstSpan(input.data(), input.size()));
                    LITERT_RETURN_IF_ERROR(model.Run(input_buffers, output_buffers));

                    output_buffers[0].Read<float>(absl::MakeSpan(output));
                    complete = true;
#endif // USE_ONNX / USE_LITERT
                    for (int i = 0; i < (2 * w) * (2 * h); i++) {
                        for (int c = 0; c < 3; c++) {
                            int byte = std::round(output[c * (2 * w) * (2 * h) + i] * 255);
                            dest[4 * i + c] = std::max(0, std::min(255, byte));
                        }
                    }
                }
                if (info->width() * scale_ / 100.0 != w) {
                    int w_resize = std::round(info->width() * scale_ / 100.0);
                    int h_resize = std::round(info->height() * scale_ / 100.0);
                    std::vector<unsigned char> resize;
                    resize.resize(w_resize * h_resize * 4);

                    SDL_Surface *in = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_ABGR8888, dest.data(), w * 4);
                    SDL_Surface *out = SDL_CreateSurface(w_resize, h_resize, SDL_PIXELFORMAT_ABGR8888);
                    SDL_ClearSurface(out, 0, 0, 0, 0);
                    SDL_BlitSurfaceScaled(in, nullptr, out, nullptr, SDL_SCALEMODE_LINEAR);
                    SDL_LockSurface(out);
                    memcpy(resize.data(), out->pixels, sizeof(unsigned char) * w_resize * h_resize * 4);
                    SDL_UnlockSurface(out);
                    SDL_DestroySurface(in);
                    SDL_DestroySurface(out);

                    dest = resize;
                    w = w_resize;
                    h = h_resize;
                }
                for (int i = 0; i < w * h; i++) {
                    dest[4 * i + 3] = alpha[4 * i + 3];
                }
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    if (scale == scale_) {
                        if (cache_.contains(p)) {
                            const auto &img = cache_.at(p);
                            cache_[p] = std::make_shared<ImageInfo>(dest, w, h, true, img->region());
                        }
                    }
                }
                LOG("upconverted!");
            }
#if defined(USE_ONNX)
        }
        catch (Ort::Exception &e) {
            LOG(e.what());
        }
#endif // USE_ONNX
        return 0;
    }

    void ImageCache::setUseSelfAlpha(bool use) {
        use_self_alpha_ = use;
    }

    void ImageCache::setScale(int scale) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (scale != scale_) {
            scale_ = scale;
            cache_.clear();
        }
    }

    std::shared_ptr<ImageInfo> ImageCache::load(const ImagePath &path, SDL_Surface *in) {
        SDL_Surface *abgr = SDL_ConvertSurface(in, SDL_PIXELFORMAT_ABGR8888);
        int w = abgr->w, h = abgr->h;
        std::vector<unsigned char> data;
        data.resize(w * h * 4);
        SDL_LockSurface(abgr);
        unsigned char *p = static_cast<unsigned char *>(abgr->pixels);
        for (int i = 0; i < w * h; i++) {
            // alpha: 0なら全て0にする
            if (p[4 * i + 3] == 0) {
                data[4 * i + 0] = 0;
                data[4 * i + 1] = 0;
                data[4 * i + 2] = 0;
                data[4 * i + 3] = 0;
            }
            else {
                data[4 * i + 0] = p[4 * i + 0];
                data[4 * i + 1] = p[4 * i + 1];
                data[4 * i + 2] = p[4 * i + 2];
                data[4 * i + 3] = p[4 * i + 3];
            }
        }
        SDL_UnlockSurface(abgr);
        SDL_DestroySurface(abgr);
        if (!path.use_self_alpha && !path.index.has_value()) {
            auto pna_filename = path.path.parent_path() / path.path.stem();
            pna_filename += ".pna";
            SDL_Surface *pna_in;
            if (std::filesystem::is_regular_file(pna_filename) && (pna_in = IMG_Load(pna_filename.string().c_str())) != nullptr && w == pna_in->w && h == pna_in->h) {
                SDL_Surface *pna_abgr = SDL_ConvertSurface(pna_in, SDL_PIXELFORMAT_ABGR8888);
                SDL_DestroySurface(pna_in);
                SDL_LockSurface(pna_abgr);
                unsigned char *pna = static_cast<unsigned char *>(pna_abgr->pixels);
                for (int i = 0; i < w * h; i++) {
                    int alpha = pna[4 * i];
                    data[4 * i + 3] = alpha;
                }
                SDL_UnlockSurface(pna_abgr);
                SDL_DestroySurface(pna_abgr);
            }
            else {
                int r = data[0 + 0];
                int g = data[0 + 1];
                int b = data[0 + 2];
                for (int i = 0; i < w * h; i++) {
                    if (data[4 * i + 0] == r && data[4 * i + 1] == g && data[4 * i + 2] == b) {
                        data[4 * i + 0] = 0;
                        data[4 * i + 1] = 0;
                        data[4 * i + 2] = 0;
                        data[4 * i + 3] = 0;
                    }
                }
            }
        }
        // そのままだとalphaが0とそうでない部分の境界で
        // alpha-blendがうまくいかなくなるので
        // alpha>0なピクセルの値をalpha=0なピクセルに伝播させる
        {
            std::vector<unsigned char> blurred;
            blurred.resize(data.size());
            const int blur[3][3] = {
                {1, 2, 1},
                {2, 4, 2},
                {1, 2, 1},
            };
            auto in = [](int x, int y, int w, int h) {
                if (x < 0) {
                    return false;
                }
                if (y < 0) {
                    return false;
                }
                if (x >= w) {
                    return false;
                }
                if (y >= h) {
                    return false;
                }
                return true;
            };
            for (int y = 0; y < h; y++) {
                for (int x = 0; x < w; x++) {
                    double n = 0.0;
                    int sum[4] = {};
                    for (int j = -1; j <= 1; j++) {
                        for (int i = -1; i <= 1; i++) {
                            if (in(x + i, y + j, w, h)) {
                                int index = 4 * ((y + j) * w + (x + i));
                                // alpha>0なピクセルを伝播させるため
                                // alpha=0なら無視する
                                if (data[index + 3] == 0) {
                                    continue;
                                }
                                auto factor = blur[1 + j][1 + i];
                                n += factor;
                                sum[0] += data[index + 0] * factor;
                                sum[1] += data[index + 1] * factor;
                                sum[2] += data[index + 2] * factor;
                                sum[3] += data[index + 3] * factor;
                            }
                        }
                    }
                    int index = 4 * (y * w + x);
                    blurred[index + 0] = std::min(255.0, std::ceil(sum[0] / n));
                    blurred[index + 1] = std::min(255.0, std::ceil(sum[1] / n));
                    blurred[index + 2] = std::min(255.0, std::ceil(sum[2] / n));
                    blurred[index + 3] = std::min(255.0, std::ceil(sum[3] / n));
                }
            }
            for (int i = 0; i < w * h; i++) {
                // alpha以外を伝播
                if (blurred[4 * i + 3] > 0 && data[4 * i + 3] == 0) {
                    data[4 * i + 0] = blurred[4 * i + 0];
                    data[4 * i + 1] = blurred[4 * i + 1];
                    data[4 * i + 2] = blurred[4 * i + 2];
                }
            }
        }
        return std::make_shared<ImageInfo>(data, w, h, true);
    }

    std::shared_ptr<ImageInfo> ImageCache::getOriginal(const std::filesystem::path &path, const std::optional<int> index, const std::optional<bool> use_self_alpha) {
        std::shared_ptr<ImageInfo> invalid;
        LOG("scale => ", scale_);
        LOG("file: ", path.string());
        ImagePath key = {path, index, ((use_self_alpha) ? (use_self_alpha.value()) : use_self_alpha_)};
        if (cache_orig_.contains(key)) {
            return cache_orig_.at(key);
        }
        if (index.has_value()) {
            LOG("load animation!", path);
            IMG_Animation *anim = IMG_LoadAnimation(path.string().c_str());
            if (anim == nullptr) {
                return invalid;
            }
            else {
                for (int i = 0; i < anim->count; i++) {
                    ImagePath k = {path, i};
                    cache_orig_[k] = load(k, anim->frames[i]);
                }
                IMG_FreeAnimation(anim);
            }
        }
        else {
            SDL_Surface *in = IMG_Load(path.string().c_str());
            if (in == nullptr) {
                return invalid;
            }
            else {
                cache_orig_[key] = load(key, in);
                SDL_DestroySurface(in);
            }
        }
        return cache_orig_.at(key);
    }

    std::shared_ptr<ImageInfo> ImageCache::get(const std::filesystem::path &path, const std::optional<int> index, const std::optional<bool> use_self_alpha) {
        auto p = path.is_absolute() ? path : (sorakado_dir_ / path);
        ImagePath key = {p, index, ((use_self_alpha) ? (use_self_alpha.value()) : use_self_alpha_)};
        {
            std::unique_lock<std::mutex> lock(mutex_);
            if (cache_.contains(key)) {
                return cache_.at(key);
            }
        }
        auto info = getOriginal(p, index, key.use_self_alpha);
        if (!info) {
            std::shared_ptr<ImageInfo> invalid;
            return invalid;
        }
        if (scale_ == 100) {
            cache_[key] = info;
            return cache_.at(key);
        }
        int w = std::round(info->width() * scale_ / 100.0);
        int h = std::round(info->height() * scale_ / 100.0);
        std::vector<unsigned char> resize;
        resize.resize(w * h * 4);

        SDL_Surface *in = SDL_CreateSurfaceFrom(info->width(), info->height(), SDL_PIXELFORMAT_ABGR8888, info->get().data(), info->width() * 4);
        SDL_Surface *out = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_ABGR8888);
        SDL_ClearSurface(out, 0, 0, 0, 0);
        SDL_BlitSurfaceScaled(in, nullptr, out, nullptr, SDL_SCALEMODE_LINEAR);
        SDL_LockSurface(out);
        memcpy(resize.data(), out->pixels, sizeof(unsigned char) * w * h * 4);
        SDL_UnlockSurface(out);
        SDL_DestroySurface(in);
        SDL_DestroySurface(out);

        {
            std::unique_lock<std::mutex> lock(mutex_);
            LOG("image upconv:", is_super_resolution_running_);
            if (scale_ <= 100 || !is_super_resolution_running_) {
                cache_[key] = std::make_shared<ImageInfo>(resize, w, h, true);
            }
            else {
                cache_[key] = std::make_shared<ImageInfo>(resize, w, h, false);
                queue_.push(key);
                cond_.notify_one();
            }
        }

        return cache_.at(key);
    }

    void ImageCache::clearCache() {
        std::unique_lock<std::mutex> lock(mutex_);
        cache_.clear();
        cache_orig_.clear();
    }
}
