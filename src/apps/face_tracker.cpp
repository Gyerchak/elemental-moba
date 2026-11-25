// [U-551] em_face: looks at the camera and prints what the head does, one line per frame. It keeps no picture and sends none: only these numbers, to the game that started it.
//   F <face 0/1> <yaw> <pitch> <roll> <tx> <ty> <eye L> <eye R> <mouth> <gaze x> <gaze y> <nose x>   (degrees; shares of the face's width;
//      yaw > 0 = the nose to the picture's right, pitch > 0 = looking up; [U-704] nose x = where the nose is in the picture, 0 … 1)
//   S <frames a second> <camera name>                                                           (once a second) [U-635]
//   E <message>                                                                                 (a problem; then it stops)
//   em_face --camera N [--camera-name NAME]   the camera: by its name when it is there, else the N-th (from 0)
//   em_face --list             the cameras: one line "C <number> <name>" each (none is opened)
//   em_face --image file.png   one picture, one line (to check it without a camera)
// The landmark models come from OpenSeeFace (BSD-2, face_models/OpenSeeFace-LICENSE.txt). It runs on the last processors of the machine, so the game keeps the others.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <onnxruntime_cxx_api.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#if defined(__linux__)
#include <sched.h>
#elif defined(_WIN32)
#include <windows.h>
#endif

namespace {

void keep_to_the_last_processors() {
    const unsigned n = std::max(1u, std::thread::hardware_concurrency());
#if defined(__linux__)
    if (n >= 4) {
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(n - 1, &set), CPU_SET(n - 2, &set);
        sched_setaffinity(0, sizeof set, &set);
    }
#elif defined(_WIN32)
    if (n >= 4 && n < 64) SetProcessAffinityMask(GetCurrentProcess(), (DWORD_PTR(1) << (n - 1)) | (DWORD_PTR(1) << (n - 2)));
#endif
}

struct Rgb {
    int w = 0, h = 0;
    std::vector<std::uint8_t> px;
    [[nodiscard]] const std::uint8_t* at(int x, int y) const { return &px[std::size_t(y) * std::size_t(w) * 3 + std::size_t(x) * 3]; }
};

bool from_surface(SDL_Surface* s, Rgb& out) {
    SDL_Surface* c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGB24);
    if (!c) return false;
    out.w = c->w, out.h = c->h;
    out.px.resize(std::size_t(c->w) * std::size_t(c->h) * 3);
    for (int y = 0; y < c->h; ++y) std::copy_n(static_cast<const std::uint8_t*>(c->pixels) + std::ptrdiff_t(y) * c->pitch, std::size_t(c->w) * 3, out.px.data() + std::size_t(y) * std::size_t(c->w) * 3);
    SDL_DestroySurface(c);
    return true;
}

// a piece of the picture as the models want it: n × n, channels first, normalised like ImageNet
std::vector<float> tensor(const Rgb& im, float x0, float y0, float x1, float y1, int n) {
    static constexpr float kMean[3] = {0.485f, 0.456f, 0.406f}, kStd[3] = {0.229f, 0.224f, 0.225f};
    std::vector<float> t(std::size_t(3 * n * n));
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const int sx = std::clamp(int(x0 + (x1 - x0) * (float(i) + 0.5f) / float(n)), 0, im.w - 1), sy = std::clamp(int(y0 + (y1 - y0) * (float(j) + 0.5f) / float(n)), 0, im.h - 1);
            const std::uint8_t* p = im.at(sx, sy);
            for (int c = 0; c < 3; ++c) t[std::size_t(c * n * n + j * n + i)] = (float(p[c]) / 255.f - kMean[c]) / kStd[c];
        }
    return t;
}

float logit(float p, float factor) {
    p = std::clamp(p, 1e-7f, 1.f - 1e-7f);
    return std::log(p / (1 - p)) / factor;
}

struct Net {
    Ort::Session session;
    std::vector<std::vector<float>> run(std::vector<float>& input, int n) {
        const std::array<std::int64_t, 4> shape{1, 3, n, n};
        Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        Ort::Value in = Ort::Value::CreateTensor<float>(mem, input.data(), input.size(), shape.data(), shape.size());
        Ort::AllocatorWithDefaultOptions al;
        const auto iname = session.GetInputNameAllocated(0, al);
        const char* inames[] = {iname.get()};
        std::vector<Ort::AllocatedStringPtr> keep;
        std::vector<const char*> onames;
        for (std::size_t i = 0; i < session.GetOutputCount(); ++i) keep.push_back(session.GetOutputNameAllocated(i, al)), onames.push_back(keep.back().get());
        auto outs = session.Run(Ort::RunOptions{nullptr}, inames, &in, 1, onames.data(), onames.size());
        std::vector<std::vector<float>> res;
        for (auto& o : outs) {
            const auto cnt = o.GetTensorTypeAndShapeInfo().GetElementCount();
            res.emplace_back(o.GetTensorData<float>(), o.GetTensorData<float>() + cnt);
        }
        return res;
    }
};

struct Tracker {
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR, "em_face"};
    Ort::SessionOptions opt;
    std::unique_ptr<Net> detect, marks, gaze;
    bool have_box = false;
    float bx = 0, by = 0, bw = 0, bh = 0;
    int since_detect = 0;
    static inline const char* folder = "face_models/";

    bool load() {
        opt.SetIntraOpNumThreads(2), opt.SetInterOpNumThreads(1);
        auto path = [](const char* f) {
#if defined(_WIN32)
            const std::string s = std::string(folder) + f;
            return std::wstring(s.begin(), s.end());
#else
            return std::string(folder) + f;
#endif
        };
        try {
            detect = std::make_unique<Net>(Net{Ort::Session(env, path("mnv3_detection_opt.onnx").c_str(), opt)});
            marks = std::make_unique<Net>(Net{Ort::Session(env, path("lm_model1_opt.onnx").c_str(), opt)});
            gaze = std::make_unique<Net>(Net{Ort::Session(env, path("mnv3_gaze32_split_opt.onnx").c_str(), opt)});
        } catch (const std::exception& e) {
            std::printf("E models: %s\n", e.what());
            std::fflush(stdout);
            return false;
        }
        return true;
    }

    bool find_face(const Rgb& im) {
        auto t = tensor(im, 0, 0, float(im.w), float(im.h), 224);
        const auto out = detect->run(t, 224);
        if (out.size() < 2) return false;
        const auto& o = out[0];
        const auto& mp = out[1];
        float best = 0.6f;
        int bx2 = -1, by2 = -1;
        for (int y = 0; y < 56; ++y)
            for (int x = 0; x < 56; ++x) {
                const float c = o[std::size_t(y * 56 + x)];
                if (c >= best && c == mp[std::size_t(y * 56 + x)]) best = c, bx2 = x, by2 = y;
            }
        if (bx2 < 0) return false;
        const float r = o[std::size_t(56 * 56 + by2 * 56 + bx2)] * 112.f;
        const float sx = float(im.w) / 224.f, sy = float(im.h) / 224.f;
        bx = (float(bx2 * 4) - r) * sx, by = (float(by2 * 4) - r) * sy, bw = 2 * r * sx, bh = 2 * r * sy;
        return true;
    }

    // one frame → one line
    void frame(const Rgb& im) {
        if (!have_box || ++since_detect > 30) {
            since_detect = 0;
            have_box = find_face(im);
        }
        if (!have_box) return none();
        const float x1 = bx - bw * 0.1f, y1 = by - bh * 0.125f, x2 = bx + bw * 1.1f, y2 = by + bh * 1.125f;
        auto t = tensor(im, x1, y1, x2, y2, 224);
        const auto out = marks->run(t, 224);
        if (out.empty()) return none();
        const auto& o = out[0];
        constexpr int kN = 28, kL = 66;
        std::array<float, kL> lx{}, ly{};
        float conf = 0;
        const float res = 223.f, sx = (x2 - x1) / res, sy = (y2 - y1) / res;
        for (int l = 0; l < kL; ++l) {
            int bi = 0;
            float bv = -1;
            for (int i = 0; i < kN * kN; ++i)
                if (const float v = o[std::size_t(l * kN * kN + i)]; v > bv) bv = v, bi = i;
            conf += bv;
            const float off_row = res * logit(o[std::size_t((l + kL) * kN * kN + bi)], 16.f), off_col = res * logit(o[std::size_t((l + 2 * kL) * kN * kN + bi)], 16.f);
            ly[std::size_t(l)] = y1 + sy * (res * float(bi / kN) / 27.f + off_row);
            lx[std::size_t(l)] = x1 + sx * (res * float(bi % kN) / 27.f + off_col);
        }
        conf /= float(kL);
        if (conf < 0.5f) {
            have_box = false;
            return none();
        }
        const auto dist = [&](int a, int b) { return std::hypot(lx[std::size_t(a)] - lx[std::size_t(b)], ly[std::size_t(a)] - ly[std::size_t(b)]); };
        const auto mean_x = [&](std::initializer_list<int> v) { float s = 0; for (int i : v) s += lx[std::size_t(i)]; return s / float(v.size()); };
        const auto mean_y = [&](std::initializer_list<int> v) { float s = 0; for (int i : v) s += ly[std::size_t(i)]; return s / float(v.size()); };
        const float face_w = std::max(1.f, dist(0, 16));
        // the head, from where the nose is between the sides of the face and between the eyes and the chin
        const float along = (lx[30] - lx[0]) / std::max(1.f, lx[16] - lx[0]);
        const float yaw = (along - 0.5f) * 115.f;
        const float eye_y = mean_y({36, 39, 42, 45}), eye_x = mean_x({36, 39, 42, 45});
        const float down = (ly[30] - eye_y) / std::max(1.f, ly[8] - eye_y);
        const float pitch = (0.42f - down) * 150.f;
        const float roll = std::atan2(ly[45] - ly[36], lx[45] - lx[36]) * 57.3f;
        const float tx = (eye_x - float(im.w) / 2) / face_w, ty = (eye_y - float(im.h) / 2) / face_w;
        const float eye_l = (dist(37, 41) + dist(38, 40)) / (2 * std::max(1.f, dist(36, 39))), eye_r = (dist(43, 47) + dist(44, 46)) / (2 * std::max(1.f, dist(42, 45)));
        const float nose = std::max(1.f, (dist(27, 28) + dist(28, 29) + dist(29, 30)) / 3);
        const float mouth = std::abs(mean_y({59, 60, 61}) - mean_y({63, 64, 65})) / nose / 3.f;
        // the eyes: where the pupil is inside each eye
        float gx = 0, gy = 0;
        for (const auto [a, b] : {std::pair{36, 39}, std::pair{42, 45}}) {
            const float cx = (lx[std::size_t(a)] + lx[std::size_t(b)]) / 2, cy = (ly[std::size_t(a)] + ly[std::size_t(b)]) / 2, half = std::max(4.f, dist(a, b) * 0.75f);
            auto et = tensor(im, cx - half, cy - half, cx + half, cy + half, 32);
            const auto g = gaze->run(et, 32);
            if (g.empty()) continue;
            int bi = 0;
            float bv = -1;
            for (int i = 0; i < 64; ++i)
                if (g[0][std::size_t(i)] > bv) bv = g[0][std::size_t(i)], bi = i;
            const float row = float(bi / 8) * 4 + 32 * logit(g[0][std::size_t(64 + bi)], 8.f), col = float(bi % 8) * 4 + 32 * logit(g[0][std::size_t(128 + bi)], 8.f);
            gx += (col / 16 - 1) / 2, gy += (row / 16 - 1) / 2;
        }
        std::printf("F 1 %.2f %.2f %.2f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f\n", yaw, pitch, roll, tx, ty, eye_l, eye_r, mouth, gx, gy, lx[30] / float(im.w));
        std::fflush(stdout);
        // the box follows the face
        const auto [nx, xx] = std::minmax_element(lx.begin(), lx.end());
        const auto [ny, xy] = std::minmax_element(ly.begin(), ly.end());
        const float s = std::max(*xx - *nx, *xy - *ny) * 1.1f;
        bx = (*nx + *xx) / 2 - s / 2, by = (*ny + *xy) / 2 - s / 2 - s * 0.05f, bw = bh = s;
    }
    static void none() {
        std::puts("F 0 0 0 0 0 0 1 1 0 0 0 0");
        std::fflush(stdout);
    }
};

}  // namespace

int main(int argc, char** argv) {
    keep_to_the_last_processors();
    int camera = 0;
    std::string image, camera_name;
    bool list = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--camera" && more) camera = std::atoi(argv[++i]);
        else if (a == "--camera-name" && more) camera_name = argv[++i];  // [U-635]
        else if (a == "--image" && more) image = std::filesystem::absolute(argv[++i]).string();  // [U-704] (it moves to the models' folder below)
        else if (a == "--list") list = true;
    }
    if (list) {  // [U-635] for diagnostics: what SDL sees (the game lists the same names in Options)
        if (!SDL_Init(SDL_INIT_CAMERA)) {
            std::printf("E %s\n", SDL_GetError());
            return 4;
        }
        int n = 0;
        SDL_CameraID* ids = SDL_GetCameras(&n);
        for (int i = 0; i < n; ++i) std::printf("C %d %s\n", i, SDL_GetCameraName(ids[i]));
        if (n == 0) std::puts("E no camera found");
        SDL_free(ids);
        SDL_Quit();
        return n == 0 ? 5 : 0;
    }
    if (const char* base = SDL_GetBasePath()) {  // the models are in the game's folder (next to the program, or above it)
        for (const std::string& d : {std::string("."), std::string(base), std::string(base) + "/.."})
            if (SDL_GetPathInfo((d + "/face_models/lm_model1_opt.onnx").c_str(), nullptr)) {
                std::error_code ec;
                std::filesystem::current_path(d, ec);
                break;
            }
    }
    Tracker tr;
    if (!tr.load()) return 2;
    if (!image.empty()) {
        SDL_Surface* s = SDL_LoadSurface(image.c_str());  // [U-635] PNG, BMP (and JPG where SDL can)
        Rgb im;
        if (!s || !from_surface(s, im)) {
            std::puts("E cannot read the picture");
            return 3;
        }
        tr.frame(im);
        return 0;
    }
    if (!SDL_Init(SDL_INIT_CAMERA)) {
        std::printf("E %s\n", SDL_GetError());
        return 4;
    }
    int n = 0;
    SDL_CameraID* ids = SDL_GetCameras(&n);
    if (!ids || n == 0) {
        std::puts("E no camera found");
        std::fflush(stdout);
        return 4;
    }
    int pick = std::clamp(camera, 0, n - 1);
    for (int i = 0; i < n; ++i)  // [U-635] the camera picked by its name (the numbers can change when cameras come and go)
        if (const char* nm = SDL_GetCameraName(ids[i]); nm && !camera_name.empty() && camera_name == nm) pick = i;
    const SDL_CameraSpec spec{SDL_PIXELFORMAT_UNKNOWN, SDL_COLORSPACE_UNKNOWN, 640, 480, 30, 1};
    const std::string used = SDL_GetCameraName(ids[pick]) ? SDL_GetCameraName(ids[pick]) : "camera";
    SDL_Camera* cam = SDL_OpenCamera(ids[pick], &spec);
    SDL_free(ids);
    if (!cam) {
        std::printf("E %s\n", SDL_GetError());
        std::fflush(stdout);
        return 6;
    }
    Rgb im;
    int frames = 0;
    Uint64 counted_at = SDL_GetTicks();
    for (bool run = true; run;) {
        SDL_Event e;
        while (SDL_PollEvent(&e))
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_CAMERA_DEVICE_DENIED) run = false;
        Uint64 ts = 0;
        if (SDL_Surface* f = SDL_AcquireCameraFrame(cam, &ts)) {
            if (from_surface(f, im)) tr.frame(im), ++frames;
            SDL_ReleaseCameraFrame(cam, f);
        } else {
            SDL_Delay(4);
        }
        if (const Uint64 now = SDL_GetTicks(); now - counted_at >= 1000) {  // [U-635] the game shows it: the camera works, this fast
            std::printf("S %.1f %s\n", double(frames) * 1000.0 / double(now - counted_at), used.c_str());
            std::fflush(stdout);
            frames = 0, counted_at = now;
        }
    }
    SDL_CloseCamera(cam);
    return 0;
}
