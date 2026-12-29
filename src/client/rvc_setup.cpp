#include "client/rvc_setup.hpp"
#include "client/rvc_paths.hpp"
#include "client/rvc_catalog.hpp"
#include "client/locale.hpp"
#include <mutex>
#include <string>
#include <vector>

namespace em::rvc {
namespace {
// The file dialog may call back from another thread, including after the
// player has left the Voice page. Never capture the Options screen or App.
struct FileChoice {
    std::mutex guard;
    bool complete = false;
    bool error = false;
    std::string path;
};
FileChoice& choice() {
    static auto* value = new FileChoice;
    return *value;
}
enum class Job { None, Choosing, Install, Import, Starters };
Job job = Job::None;
SDL_Process* process = nullptr;
int model_rate = 0;
const char* message = nullptr;

void SDLCALL chosen(void*, const char* const* paths, int) {
    auto& result=choice();
    std::lock_guard lock(result.guard);
    result.error = !paths;
    result.path = (paths && paths[0]) ? paths[0] : "";
    result.complete = true;
}

bool confirm(SDL_Window* win, const char* title, const char* body) {
    const std::string cancel=loc::tr("Cancel"), yes=loc::tr("Continue");
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,0,cancel.c_str()}, {0,1,yes.c_str()}};
    const std::string heading=loc::tr(title), content=loc::tr(body);
    const SDL_MessageBoxData dialog{SDL_MESSAGEBOX_INFORMATION,win,heading.c_str(),content.c_str(),2,buttons,nullptr};
    int pressed=0;
    return SDL_ShowMessageBox(&dialog,&pressed) && pressed==1;
}

fs::path setup_python() {
    const auto custom=local_path("EM_RVC_SETUP_PYTHON",{});
    if (!custom.empty()) return custom;
    // Do not execute a PATH entry from the current mod or working directory.
#if defined(_WIN32)
    const auto local=local_path("LOCALAPPDATA",home_directory()/"AppData"/"Local");
    for (const auto* suffix : {"Python312","Python311"}) {
        const auto candidate=local/"Programs"/"Python"/suffix/"python.exe";
        if (regular(candidate)) return candidate;
        const auto shared=local_path("ProgramFiles",{})/suffix/"python.exe";
        if (regular(shared)) return shared;
    }
#elif defined(__linux__)
    for (const auto* name : {"python3.12","python3.11"})
        for (const auto& dir : {fs::path("/usr/bin"),fs::path("/usr/local/bin"),home_directory()/".local/bin"})
            if (regular(dir/name)) return dir/name;
#endif
    return {};
}

void launch(Job next, const std::string& model={}) {
    job=Job::None;
    const auto rt=Runtime::locate();
    const auto script=rt.worker.parent_path()/(next==Job::Install ? "setup_rvc.py" : next==Job::Starters ? "starter_voices.py" : "import_voice.py");
    const auto python=next==Job::Install ? setup_python() : rt.python;
    if (!regular(python)) {
        message="Python 3.11 or 3.12 required. See the voice setup guide.";
        return;
    }
    if (!regular(script)) {
        message="Setup files missing. Reinstall the desktop package.";
        return;
    }
    const auto py=python.string(), tool=script.string(), hz=std::to_string(model_rate);
    std::vector<const char*> args{py.c_str(),"-I",tool.c_str()};
    if (next==Job::Install || next==Job::Starters) args.push_back("--install");
    else args.insert(args.end(),{"--rate",hz.c_str(),"--confirm-authorized","--",model.c_str()});
    args.push_back(nullptr);
    auto props=SDL_CreateProperties();
    if (props) {
        const bool ok =
            SDL_SetPointerProperty(props,SDL_PROP_PROCESS_CREATE_ARGS_POINTER,args.data()) &&
            SDL_SetNumberProperty(props,SDL_PROP_PROCESS_CREATE_STDIN_NUMBER,SDL_PROCESS_STDIO_NULL) &&
            SDL_SetNumberProperty(props,SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER,SDL_PROCESS_STDIO_NULL) &&
            SDL_SetNumberProperty(props,SDL_PROP_PROCESS_CREATE_STDERR_NUMBER,SDL_PROCESS_STDIO_NULL);
        if (ok) process=SDL_CreateProcessWithProperties(props);
        SDL_DestroyProperties(props);
    }
    if (!process) {
        message="Cannot start voice setup. See the voice setup guide.";
        return;
    }
    job=next;
    message=job==Job::Install ? "Installing local GPU tools. Keep the game open." :
        job==Job::Starters ? "Downloading five starter voices..." : "Importing a local voice model...";
}
} // namespace

bool setup_busy() { return job!=Job::None; }
const char* setup_status() { return message; }

void confirm_install(SDL_Window* win) {
    if (setup_busy() || !confirm(win,"Install GPU support",
        "Download several GB of Python packages and two helper models from GitHub, PyTorch, PyPI and Hugging Face? This optional installation uses your local user folder. No voice recordings are uploaded. Starter voices or your own model can be added separately.")) return;
    launch(Job::Install);
}
void confirm_starters(SDL_Window* win) {
    if (setup_busy() || !confirm(win,"Get five starter voices",
        "Download 275 MB from the W-Okada sample library on Hugging Face? The five AISO voices by Tsuruno use the MIT license. They are stored separately from your own models. By champion will use them for unassigned kits.")) return;
    launch(Job::Starters);
}
void confirm_import(SDL_Window* win,int rate) {
    if (setup_busy() || (rate!=32000 && rate!=40000 && rate!=48000) ||
        !confirm(win,"Import a local voice",
            "Choose a trusted RVC v2 F0 .pth export only if you have permission to use this model and voice. A copy goes into a new local slot. No file is uploaded.")) return;
    job=Job::Choosing;
    model_rate=rate;
    message="Choose a local voice file";
    static constexpr SDL_DialogFileFilter filter[]={{"RVC v2","pth"}};
    SDL_ShowOpenFileDialog(chosen,nullptr,win,filter,1,nullptr,false);
}

void poll_setup() {
    if (job==Job::Choosing) {
        auto& current=choice();
        std::string model;
        {
            std::lock_guard lock(current.guard);
            if (!current.complete) return;
            current.complete=false;
            model=std::move(current.path);
            job=Job::None;
            message=current.error ? "Could not open the file picker." : nullptr;
        }
        if (!model.empty()) launch(Job::Import,model);
    }
    if (!process) return;
    int rc=-1;
    if (!SDL_WaitProcess(process,false,&rc)) return;
    SDL_DestroyProcess(process);
    process=nullptr;
    refresh_slots();
    if (job==Job::Starters)
        message=rc==0 && starters_ready() ? "Five starter voices are ready. Choose By champion or a model." : "Voice download failed. Check your connection and try again.";
    else if (job==Job::Install)
        message=rc==0 && installed() ? "GPU tools installed. Choose starter voices or import a model." : "GPU setup failed. See the voice setup guide.";
    else
        message=rc==0 ? "Model copied. Select the new slot to verify it on your GPU." : "Voice import failed. Check the file and available slots.";
    job=Job::None;
}
} // namespace em::rvc
