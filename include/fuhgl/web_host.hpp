#pragma once

/// @file web_host.hpp
/// @brief Optional main-thread browser text and file services.
/// Unlike the synchronous native Window clipboard/files API, browser
/// operations require permission or user activation and may complete later.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fuhgl::web {

/// UTF-8 snapshot of an accessible, host-supplied textarea. During IME
/// composition the text is a draft; do not commit it to gameplay/editor data.
/// When tooLarge is set the text is empty and must not replace the model.
struct TextSnapshot {
    std::string utf8;
    bool composing = false;
    bool tooLarge = false;
    std::uint64_t revision = 0; ///< changes when text or either flag changes
};

enum class HostOperation { ClipboardRead, ClipboardWrite, ImportFile, DownloadFile };
enum class HostStatus { Success, Cancelled, Unavailable, Denied, TooLarge, InvalidInput, Failed };

struct HostResult {
    HostOperation operation = HostOperation::ClipboardRead;
    HostStatus status = HostStatus::Failed;
    std::string filename; ///< browser basename or requested download name, never a path
    std::vector<std::uint8_t> bytes; ///< clipboard UTF-8 or imported file bytes; empty otherwise
};

/// RAII browser host adapter. At most one active instance per WASM module.
/// At most one operation may be in flight (including an unconsumed result).
/// Stop before destroying the window. Pending promises may finish externally,
/// but their stale results cannot reach a stopped/restarted adapter.
class HostServices {
public:
    static constexpr std::size_t maxTextBytes = 64 * 1024;
    static constexpr std::size_t maxFileBytes = 16 * 1024 * 1024;
    HostServices();
    ~HostServices();
    HostServices(const HostServices&) = delete;
    HostServices& operator=(const HostServices&) = delete;
    HostServices(HostServices&&) = delete;
    HostServices& operator=(HostServices&&) = delete;

    /// Attach to host <textarea id="fuhgl-text">. No focus is stolen.
    bool start();
    void stop();
    bool isActive() const;

    /// Read one snapshot per animation frame. Keep a copy to retain it.
    const TextSnapshot& pollText();
    /// Set valid UTF-8 text without synthesizing keystrokes or interrupting IME.
    bool setText(std::string_view utf8);

    /// Returns true if an operation was accepted; inspect pollResult() for
    /// success/failure. False means inactive or busy. Invoke synchronously
    /// from a trusted user gesture (browser requests may require activation).
    bool requestClipboardRead();
    bool requestClipboardWrite(std::string_view utf8);
    bool requestImport();
    /// Requests a browser download, not proof of persistence to disk.
    /// Filename must be a single UTF-8 basename, not an absolute/relative path.
    bool requestDownload(std::string_view filename, const std::vector<std::uint8_t>& bytes);
    bool busy() const;
    std::optional<HostResult> pollResult();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace fuhgl::web
