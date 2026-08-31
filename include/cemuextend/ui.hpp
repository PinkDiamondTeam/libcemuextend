#pragma once

#include "cemuextend/guest.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace cemuextend::guest {

using UiHandle = std::uint32_t;
using UiMode = wire::UiMode;
using UiSurface = wire::UiSurface;
using UiCloseReason = wire::UiCloseReason;

struct UiOpenOptions {
    UiMode mode{UiMode::Window};
    UiSurface surface{UiSurface::Tv};
    bool visible{true};
    bool interactive{};
    std::int32_t width{};
    std::int32_t height{};
    std::string contextJson{"{}"};
};

struct UiOpenResult {
    wire::Status status{wire::Status::ProtocolError};
    UiHandle handle{};
    [[nodiscard]] explicit operator bool() const noexcept {
        return status == wire::Status::Ok && handle != 0;
    }
};

struct UiBounds {
    std::int32_t x{};
    std::int32_t y{};
    std::int32_t width{};
    std::int32_t height{};
};

struct UiMessage {
    UiHandle handle{};
    std::string name;
    std::string dataJson;
};

class UiCall {
public:
    UiCall() = default;

    [[nodiscard]] UiHandle Handle() const noexcept;
    [[nodiscard]] std::uint32_t CallId() const noexcept;
    [[nodiscard]] std::string_view Method() const noexcept;
    [[nodiscard]] std::string_view DataJson() const noexcept;
    [[nodiscard]] bool IsCancelled() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

    [[nodiscard]] wire::Error Resolve(std::string_view json = "null");
    [[nodiscard]] wire::Error Reject(std::string_view code, std::string_view message,
                                     std::string_view detailsJson = "null");
    [[nodiscard]] wire::Error ResolveAcknowledged(std::string_view json,
                                                  ResponseCallback callback);
    [[nodiscard]] wire::Error RejectAcknowledged(std::string_view code,
                                                 std::string_view message,
                                                 std::string_view detailsJson,
                                                 ResponseCallback callback);

private:
    struct Impl;
    explicit UiCall(std::shared_ptr<Impl> impl) : impl_(std::move(impl)) {}
    std::shared_ptr<Impl> impl_;
    friend class UiClient;
};

class UiClient {
public:
    using OpenCallback = std::function<void(const UiOpenResult&)>;
    using CallHandler = std::function<void(UiCall)>;
    using MessageHandler = std::function<void(const UiMessage&)>;
    using ReadyHandler = std::function<void(UiHandle, std::string_view)>;
    using ClosedHandler = std::function<void(UiHandle, UiCloseReason)>;
    using BoundsHandler = std::function<void(UiHandle, const UiBounds&)>;
    using FocusHandler = std::function<void(UiHandle, bool)>;
    using ErrorHandler = std::function<void(UiHandle, std::string_view)>;

    explicit UiClient(Client& client);
    ~UiClient();
    UiClient(const UiClient&) = delete;
    UiClient& operator=(const UiClient&) = delete;

    [[nodiscard]] wire::Error Initialize();
    void Shutdown();

    [[nodiscard]] wire::Error Open(std::string_view viewId, const UiOpenOptions& options,
                                   OpenCallback callback);
    [[nodiscard]] wire::Error Close(UiHandle handle, ResponseCallback callback = {});
    [[nodiscard]] wire::Error Emit(UiHandle handle, std::string_view event,
                                   std::string_view json = "null", ResponseCallback callback = {});
    [[nodiscard]] wire::Error SetVisible(UiHandle handle, bool visible,
                                        ResponseCallback callback = {});
    [[nodiscard]] wire::Error SetBounds(UiHandle handle, const UiBounds& bounds,
                                       ResponseCallback callback = {});
    [[nodiscard]] wire::Error Focus(UiHandle handle, ResponseCallback callback = {});
    [[nodiscard]] wire::Error SetTitle(UiHandle handle, std::string_view title,
                                      ResponseCallback callback = {});
    [[nodiscard]] wire::Error SetInteractive(UiHandle handle, bool interactive,
                                            ResponseCallback callback = {});

    [[nodiscard]] wire::Error OnCall(std::string_view method, CallHandler handler);
    [[nodiscard]] wire::Error OnMessage(std::string_view event, MessageHandler handler);
    void OnReady(ReadyHandler handler);
    void OnClosed(ClosedHandler handler);
    void OnBoundsChanged(BoundsHandler handler);
    void OnFocusChanged(FocusHandler handler);
    void OnError(ErrorHandler handler);

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

} // namespace cemuextend::guest
