#include "localization.hpp"
#include "desktop.hpp"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <spawn.h>
#include <stdexcept>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
extern char** environ;
namespace paint {
namespace {
struct WaitChild {
    pid_t child;
    void operator()() const {
        int status;
        while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
        }
    }
};
std::string run_program(const std::vector<std::string>& arguments, bool wait = true) {
    std::vector<char*> argv;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        argv.push_back(const_cast<char*>(arguments[i].c_str()));
    }
    argv.push_back(nullptr);
    int output[2];
    if (pipe(output) != 0) {
        throw std::runtime_error(tr("cannot-create-a-desktop-service-channel", "Cannot create a desktop service channel."));
    }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, output[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, output[1], STDERR_FILENO);
    if (!wait) {
        posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    }
    posix_spawn_file_actions_addclose(&actions, output[0]);
    posix_spawn_file_actions_addclose(&actions, output[1]);
    pid_t child = 0;
    const int error = posix_spawnp(&child, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(output[1]);
    if (error != 0) {
        close(output[0]);
        throw std::runtime_error(arguments[0] + ": " + std::strerror(error));
    }
    // Acquisition applications can remain open independently of Paint.
    if (!wait) {
        close(output[0]);
        std::thread(WaitChild{child}).detach();
        return "";
    }
    std::string result;
    char buffer[4096];
    for (;;) {
        const ssize_t count = read(output[0], buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            break;
        }
        if (result.size() < 65536) {
            result.append(buffer, static_cast<std::size_t>(count));
        }
    }
    close(output[0]);
    int status = 0;
    pid_t waited;
    do {
        waited = waitpid(child, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        throw std::runtime_error(arguments[0] + tr("failed-fragment", " failed. ") + result);
    }
    return result;
}
} // namespace
bool acquire_picture(std::string&) {
    try {
        static_cast<void>(run_program({"simple-scan"}, false));
    } catch (const std::exception&) {
        try {
            static_cast<void>(run_program({"xsane"}, false));
        } catch (const std::exception&) {
            throw std::runtime_error(
                tr("install-document-scanner-simple-scan-or", "Install Document Scanner (simple-scan) or XSane, then try this command again."));
        }
    }
    return false;
}
void set_wallpaper(const std::string& path) {
    const char* desktop = std::getenv("XDG_CURRENT_DESKTOP");
    const std::string name = desktop == nullptr ? "" : desktop;
    if (name.find("KDE") != std::string::npos) {
        static_cast<void>(run_program({"plasma-apply-wallpaperimage", path}));
        return;
    }
    const bool cinnamon = name.find("Cinnamon") != std::string::npos;
    if (!cinnamon && name.find("GNOME") == std::string::npos && name.find("Unity") == std::string::npos &&
        name.find("Budgie") == std::string::npos) {
        throw std::runtime_error(tr("wallpaper-integration-supports-gnome-cinnamon", "Wallpaper integration supports GNOME, Cinnamon, Budgie and KDE. Use this "
                                 "desktop's background settings with a saved picture."));
    }
    const std::string schema = cinnamon ? "org.cinnamon.desktop.background" : "org.gnome.desktop.background";
    std::string uri = "file://";
    const std::string absolute = std::filesystem::absolute(path).string();
    const char* hex = "0123456789ABCDEF";
    for (std::size_t i = 0; i < absolute.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(absolute[i]);
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            uri += static_cast<char>(c);
        } else {
            uri += '%';
            uri += hex[c >> 4];
            uri += hex[c & 15];
        }
    }
    static_cast<void>(run_program({"gsettings", "set", schema, "picture-uri", uri}));
    const std::string keys = run_program({"gsettings", "list-keys", schema});
    if (keys.find("picture-uri-dark\n") != std::string::npos) {
        static_cast<void>(run_program({"gsettings", "set", schema, "picture-uri-dark", uri}));
    }
    if (keys.find("picture-options\n") != std::string::npos) {
        static_cast<void>(run_program({"gsettings", "set", schema, "picture-options", "stretched"}));
    }
}
} // namespace paint
