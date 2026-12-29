#pragma once
#include <SDL3/SDL.h>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>

namespace em::rvc {
namespace fs = std::filesystem;
inline fs::path home_directory() {
#ifdef _WIN32
    const auto* home = std::getenv("USERPROFILE");
#else
    const auto* home = std::getenv("HOME");
#endif
    return home && fs::path(home).is_absolute() ? fs::path(home) : fs::path{};
}
inline fs::path local_path(const char* key, const fs::path& fallback) {
    const char* value = std::getenv(key);
    const auto path = value && *value ? fs::path(value) : fallback;
    return path.is_absolute() ? path.lexically_normal() : fs::path{};
}
inline bool regular(const fs::path& file) {
    std::error_code ec;
    return file.is_absolute() && fs::is_regular_file(file,ec) && !ec && fs::file_size(file,ec) > 0 && !ec;
}
inline fs::path managed_root() {
#ifdef _WIN32
    return local_path("LOCALAPPDATA",home_directory()/"AppData"/"Local")/"Elemental MOBA"/"rvc";
#else
    return home_directory()/".local"/"share"/"elemental-moba"/"rvc";
#endif
}
inline fs::path starter_root() {
    return managed_root().parent_path()/"rvc-starters";
}
struct Runtime {
    fs::path root, applio, python, worker;
    static Runtime locate() {
        Runtime rt;
        const auto home = home_directory();
        const auto managed = managed_root();
        const auto legacy = home/"voice-changer"/"server";
        std::error_code ec;
        rt.root = local_path("EM_RVC_ROOT",fs::is_directory(legacy/"model_dir",ec) ? legacy : managed/"server");
        rt.applio = local_path("EM_APPLIO_ROOT",regular(managed/"READY") ? managed/"Applio" : home/"Applio");
#if defined(_WIN32)
        rt.python = local_path("EM_RVC_PYTHON", rt.applio/".venv"/"Scripts"/"python.exe");
#else
        rt.python = local_path("EM_RVC_PYTHON", rt.applio/".venv"/"bin"/"python");
#endif
        // Scripts are installed beside our own binary. A game's working
        // directory, packs and network data can never supply executable code.
        if (const char* base = SDL_GetBasePath(); base && *base) {
            const fs::path dir(base);
            rt.worker = dir/"tools"/"voice"/"rvc_worker.py";
#if defined(__APPLE__)
            if (!regular(rt.worker)) rt.worker = (dir/".."/"Resources"/"tools"/"voice"/"rvc_worker.py").lexically_normal();
#endif
        }
        return rt;
    }
    bool available() const {
        return regular(worker) && regular(python) &&
            (regular(root/"voice_changer/RVC/inferencer/rvc_models/infer_pack/models.py") ||
             regular(managed_root()/"server/voice_changer/RVC/inferencer/rvc_models/infer_pack/models.py")) &&
            regular(applio/"rvc/lib/predictors/RMVPE.py") &&
            regular(applio/"rvc/models/embedders/contentvec/config.json") &&
            regular(applio/"rvc/models/embedders/contentvec/pytorch_model.bin") &&
            regular(applio/"rvc/models/predictors/rmvpe.pt");
    }
};
} // namespace em::rvc
