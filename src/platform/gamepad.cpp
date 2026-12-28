// F59: gamepads on Linux (evdev) and Windows (XInput); macOS is in gamepad_apple.mm.
#include "gamepad_detail.hpp"

#include <chrono>
#include <cmath>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <set>
#endif

namespace fuhgl {

PadStick padStick(float x, float y, float deadZone) {
    const float length = std::sqrt(x * x + y * y);
    if (!(length > deadZone) || deadZone >= 1.f) return {};
    const float scaled = std::min(1.f, (length - deadZone) / (1.f - deadZone)) / length;
    return {x * scaled, y * scaled};
}

#if !defined(__APPLE__)
namespace {
using Clock = std::chrono::steady_clock;
constexpr std::chrono::seconds searchEvery{2}; ///< looking for new ones costs far more than reading
}

#if defined(_WIN32)
struct Gamepads::Impl {
    // Layout of XINPUT_STATE. The library belongs to Windows and is loaded only if it is there.
    struct Raw { DWORD packet; WORD buttons; BYTE leftTrigger, rightTrigger; SHORT leftX, leftY, rightX, rightY; };
    using GetState = DWORD(WINAPI*)(DWORD, Raw*);
    HMODULE library = nullptr;
    GetState getState = nullptr;
    bool connected[4] = {};
    Clock::time_point searched{};
    bool first = true;
    Impl() {
        for (const wchar_t* name : {L"xinput1_4.dll", L"xinput9_1_0.dll"}) {
            library = LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!library) continue;
            getState = reinterpret_cast<GetState>(reinterpret_cast<void*>(GetProcAddress(library, "XInputGetState")));
            if (getState) return;
            FreeLibrary(library);
            library = nullptr;
        }
    }
    ~Impl() { if (library) FreeLibrary(library); }
    void poll(std::vector<PadState>& pads) {
        if (!getState) return;
        const auto now = Clock::now();
        const bool search = first || now - searched >= searchEvery;
        if (search) searched = now, first = false;
        for (DWORD slot = 0; slot < 4; ++slot) {
            if (!connected[slot] && !search) continue;
            Raw raw{};
            connected[slot] = getState(slot, &raw) == ERROR_SUCCESS;
            if (!connected[slot]) continue;
            PadState pad;
            pad.id = int(slot) + 1;
            pad.name = "XInput " + std::to_string(slot + 1);
            detail::xinputButtons(pad, raw.buttons);
            pad.leftX = detail::centred(raw.leftX, -32767, 32767);
            pad.leftY = detail::centred(raw.leftY, -32767, 32767);
            pad.rightX = detail::centred(raw.rightX, -32767, 32767);
            pad.rightY = detail::centred(raw.rightY, -32767, 32767);
            pad.leftTrigger = float(raw.leftTrigger) / 255.f;
            pad.rightTrigger = float(raw.rightTrigger) / 255.f;
            pads.push_back(std::move(pad));
        }
    }
};
#elif defined(__linux__)
namespace {
constexpr std::size_t bitsPerWord = sizeof(unsigned long) * 8;
struct Bits {
    unsigned long words[KEY_MAX / bitsPerWord + 1] = {};
    bool has(int bit) const { return (words[std::size_t(bit) / bitsPerWord] >> (std::size_t(bit) % bitsPerWord)) & 1ul; }
};
struct Device { int fd = -1, id = 0, vendor = 0; std::string path, name; Bits axes; };
struct Reading { const Device* device; Bits keys; };
}
struct Gamepads::Impl {
    std::vector<Device> devices;
    std::set<std::string> others; ///< looked at and no gamepad; forgotten when the node vanishes
    Clock::time_point searched{};
    bool first = true;
    int nextId = 1;
    ~Impl() { for (const auto& device : devices) ::close(device.fd); }
    void search() {
        std::set<std::string> seen;
        DIR* folder = ::opendir("/dev/input");
        if (!folder) return;
        while (const dirent* entry = ::readdir(folder)) {
            if (std::strncmp(entry->d_name, "event", 5) != 0) continue;
            const std::string path = std::string("/dev/input/") + entry->d_name;
            seen.insert(path);
            if (others.count(path) || std::any_of(devices.begin(), devices.end(), [&](const Device& d) { return d.path == path; })) continue;
            const int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) continue; // the right to read may come a moment after the device
            Bits keys;
            Device device;
            if (::ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys.words), keys.words) < 0 || !keys.has(BTN_GAMEPAD) ||
                ::ioctl(fd, EVIOCGBIT(EV_ABS, sizeof device.axes.words), device.axes.words) < 0) {
                ::close(fd);
                others.insert(path);
                continue;
            }
            input_id who{};
            char name[128] = {};
            if (::ioctl(fd, EVIOCGID, &who) >= 0) device.vendor = who.vendor;
            if (::ioctl(fd, EVIOCGNAME(sizeof name - 1), name) > 0) device.name = name;
            device.fd = fd;
            device.id = nextId++;
            device.path = path;
            devices.push_back(std::move(device));
        }
        ::closedir(folder);
        for (auto at = others.begin(); at != others.end();) at = seen.count(*at) ? std::next(at) : others.erase(at);
    }
    void poll(std::vector<PadState>& pads) {
        const auto now = Clock::now();
        if (first || now - searched >= searchEvery) searched = now, first = false, search();
        for (auto device = devices.begin(); device != devices.end();) {
            Reading reading{&*device, {}};
            // The state as a whole instead of the queue of events: nothing to lose, nothing to catch up on.
            if (::ioctl(device->fd, EVIOCGKEY(sizeof reading.keys.words), reading.keys.words) < 0) {
                ::close(device->fd); // unplugged
                device = devices.erase(device);
                continue;
            }
            PadState pad;
            pad.id = device->id;
            pad.name = device->name;
            detail::EvdevSample sample;
            sample.from = &reading;
            sample.vendor = device->vendor;
            sample.key = [](const void* from, int code) { return static_cast<const Reading*>(from)->keys.has(code); };
            sample.axis = [](const void* from, int code) {
                const Device& source = *static_cast<const Reading*>(from)->device;
                detail::EvdevSample::Axis axis;
                input_absinfo info{};
                if (source.axes.has(code) && ::ioctl(source.fd, EVIOCGABS(code), &info) >= 0) axis = {true, info.value, info.minimum, info.maximum};
                return axis;
            };
            detail::readEvdev(pad, sample);
            pads.push_back(std::move(pad));
            ++device;
        }
    }
};
#else
struct Gamepads::Impl { void poll(std::vector<PadState>&) {} };
#endif

Gamepads::Gamepads() : impl_(std::make_unique<Impl>()) {}
Gamepads::~Gamepads() = default;
const std::vector<PadState>& Gamepads::poll() {
    pads_.clear();
    impl_->poll(pads_);
    return pads_;
}
#endif // !__APPLE__

} // namespace fuhgl
