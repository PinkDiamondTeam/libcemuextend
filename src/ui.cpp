#include "cemuextend/ui.hpp"

#include <array>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace cemuextend::guest {
namespace {
constexpr std::size_t kMaximumPendingUiCalls = 64;


bool ValidUtf8(std::string_view value) {
    const auto* bytes = reinterpret_cast<const unsigned char*>(value.data());
    for (std::size_t index = 0; index < value.size();) {
        const auto first = bytes[index++];
        if (first <= 0x7f)
            continue;
        std::uint32_t codepoint{};
        std::size_t continuation{};
        if (first >= 0xc2 && first <= 0xdf) {
            codepoint = first & 0x1fU;
            continuation = 1;
        } else if (first >= 0xe0 && first <= 0xef) {
            codepoint = first & 0x0fU;
            continuation = 2;
        } else if (first >= 0xf0 && first <= 0xf4) {
            codepoint = first & 0x07U;
            continuation = 3;
        } else {
            return false;
        }
        if (continuation > value.size() - index)
            return false;
        for (std::size_t count = 0; count < continuation; ++count) {
            const auto next = bytes[index++];
            if ((next & 0xc0U) != 0x80U)
                return false;
            codepoint = (codepoint << 6U) | (next & 0x3fU);
        }
        if ((continuation == 2 && codepoint < 0x800U) ||
            (continuation == 3 && codepoint < 0x10000U) ||
            codepoint > 0x10ffffU || (codepoint >= 0xd800U && codepoint <= 0xdfffU))
            return false;
    }
    return true;
}

bool ValidName(std::string_view value) {
    if (value.empty() || value.size() > wire::kMaximumUiNameBytes || value.starts_with("cemu."))
        return false;
    for (const unsigned char character : value) {
        if (!((character >= 'a' && character <= 'z') ||
              (character >= 'A' && character <= 'Z') ||
              (character >= '0' && character <= '9') || character == '.' ||
              character == '_' || character == '-' || character == ':'))
            return false;
    }
    return true;
}

class JsonParser {
public:
    explicit JsonParser(std::string_view value) : value_(value) {}
    bool Parse() {
        Space();
        return Value(0) && (Space(), cursor_ == value_.size());
    }

private:
    void Space() {
        while (cursor_ < value_.size() && (value_[cursor_] == ' ' || value_[cursor_] == '\t' ||
               value_[cursor_] == '\n' || value_[cursor_] == '\r')) ++cursor_;
    }
    bool Literal(std::string_view value) {
        if (value_.substr(cursor_, value.size()) != value) return false;
        cursor_ += value.size();
        return true;
    }
    bool Hex4(std::uint16_t& output) {
        if (value_.size() - cursor_ < 4) return false;
        output = 0;
        for (unsigned count = 0; count < 4; ++count) {
            const char character = value_[cursor_++];
            output = static_cast<std::uint16_t>(output << 4U);
            if (character >= '0' && character <= '9') output |= character - '0';
            else if (character >= 'a' && character <= 'f') output |= character - 'a' + 10;
            else if (character >= 'A' && character <= 'F') output |= character - 'A' + 10;
            else return false;
        }
        return true;
    }
    bool String() {
        if (cursor_ >= value_.size() || value_[cursor_++] != '"') return false;
        while (cursor_ < value_.size()) {
            const unsigned char character = value_[cursor_++];
            if (character == '"') return true;
            if (character < 0x20) return false;
            if (character != '\\') continue;
            if (cursor_ >= value_.size()) return false;
            const char escape = value_[cursor_++];
            if (escape == '"' || escape == '\\' || escape == '/' || escape == 'b' ||
                escape == 'f' || escape == 'n' || escape == 'r' || escape == 't') continue;
            if (escape != 'u') return false;
            std::uint16_t code{};
            if (!Hex4(code)) return false;
            if (code >= 0xd800 && code <= 0xdbff) {
                if (value_.size() - cursor_ < 6 || value_[cursor_++] != '\\' || value_[cursor_++] != 'u')
                    return false;
                std::uint16_t low{};
                if (!Hex4(low) || low < 0xdc00 || low > 0xdfff) return false;
            } else if (code >= 0xdc00 && code <= 0xdfff) {
                return false;
            }
        }
        return false;
    }
    bool Number() {
        const auto begin = cursor_;
        if (cursor_ < value_.size() && value_[cursor_] == '-') ++cursor_;
        if (cursor_ >= value_.size()) return false;
        if (value_[cursor_] == '0') ++cursor_;
        else {
            if (value_[cursor_] < '1' || value_[cursor_] > '9') return false;
            while (cursor_ < value_.size() && value_[cursor_] >= '0' && value_[cursor_] <= '9') ++cursor_;
        }
        if (cursor_ < value_.size() && value_[cursor_] == '.') {
            ++cursor_;
            const auto digits = cursor_;
            while (cursor_ < value_.size() && value_[cursor_] >= '0' && value_[cursor_] <= '9') ++cursor_;
            if (cursor_ == digits) return false;
        }
        if (cursor_ < value_.size() && (value_[cursor_] == 'e' || value_[cursor_] == 'E')) {
            ++cursor_;
            if (cursor_ < value_.size() && (value_[cursor_] == '+' || value_[cursor_] == '-')) ++cursor_;
            const auto digits = cursor_;
            while (cursor_ < value_.size() && value_[cursor_] >= '0' && value_[cursor_] <= '9') ++cursor_;
            if (cursor_ == digits) return false;
        }
        return cursor_ > begin;
    }
    bool Value(unsigned depth) {
        if (depth > 64 || cursor_ >= value_.size()) return false;
        if (value_[cursor_] == '"') return String();
        if (value_[cursor_] == '{') return Object(depth + 1);
        if (value_[cursor_] == '[') return Array(depth + 1);
        if (value_[cursor_] == 't') return Literal("true");
        if (value_[cursor_] == 'f') return Literal("false");
        if (value_[cursor_] == 'n') return Literal("null");
        return Number();
    }
    bool Object(unsigned depth) {
        ++cursor_; Space();
        if (cursor_ < value_.size() && value_[cursor_] == '}') { ++cursor_; return true; }
        for (;;) {
            if (!String()) return false;
            Space();
            if (cursor_ >= value_.size() || value_[cursor_++] != ':') return false;
            Space();
            if (!Value(depth)) return false;
            Space();
            if (cursor_ >= value_.size()) return false;
            const char next = value_[cursor_++];
            if (next == '}') return true;
            if (next != ',') return false;
            Space();
        }
    }
    bool Array(unsigned depth) {
        ++cursor_; Space();
        if (cursor_ < value_.size() && value_[cursor_] == ']') { ++cursor_; return true; }
        for (;;) {
            if (!Value(depth)) return false;
            Space();
            if (cursor_ >= value_.size()) return false;
            const char next = value_[cursor_++];
            if (next == ']') return true;
            if (next != ',') return false;
            Space();
        }
    }
    std::string_view value_;
    std::size_t cursor_{};
};

bool ValidJson(std::string_view value, std::size_t maximum = wire::kMaximumUiJsonBytes) {
    return !value.empty() && value.size() <= maximum && ValidUtf8(value) && JsonParser(value).Parse();
}

template <typename T>
void Append(std::vector<std::byte>& output, const T& value) {
    const auto* begin = reinterpret_cast<const std::byte*>(&value);
    output.insert(output.end(), begin, begin + sizeof(value));
}

void AppendText(std::vector<std::byte>& output, std::string_view value) {
    const auto* begin = reinterpret_cast<const std::byte*>(value.data());
    output.insert(output.end(), begin, begin + value.size());
}

std::string EscapeJson(std::string_view value) {
    std::string output;
    output.reserve(value.size() + 2);
    output.push_back('"');
    constexpr char hex[] = "0123456789abcdef";
    for (const unsigned char character : value) {
        switch (character) {
        case '"': output += "\\\""; break;
        case '\\': output += "\\\\"; break;
        case '\b': output += "\\b"; break;
        case '\f': output += "\\f"; break;
        case '\n': output += "\\n"; break;
        case '\r': output += "\\r"; break;
        case '\t': output += "\\t"; break;
        default:
            if (character < 0x20) {
                output += "\\u00";
                output.push_back(hex[character >> 4U]);
                output.push_back(hex[character & 0x0fU]);
            } else {
                output.push_back(static_cast<char>(character));
            }
        }
    }
    output.push_back('"');
    return output;
}

std::uint64_t CallKey(UiHandle handle, std::uint32_t callId) {
    return (static_cast<std::uint64_t>(handle) << 32U) | callId;
}

struct DecodedMessage {
    wire::UiMessageHeader header{};
    std::string name;
    std::string json;
};

bool DecodeMessage(std::span<const std::byte> payload, DecodedMessage& output) {
    if (payload.size() < sizeof(output.header))
        return false;
    std::memcpy(&output.header, payload.data(), sizeof(output.header));
    const auto nameBytes = output.header.nameBytes.get();
    const auto jsonBytes = output.header.jsonBytes.get();
    if (output.header.flags.get() != 0 || nameBytes > wire::kMaximumUiNameBytes ||
        jsonBytes > wire::kMaximumUiJsonBytes ||
        nameBytes > payload.size() - sizeof(output.header) ||
        jsonBytes != payload.size() - sizeof(output.header) - nameBytes)
        return false;
    const auto* text = reinterpret_cast<const char*>(payload.data() + sizeof(output.header));
    output.name.assign(text, nameBytes);
    output.json.assign(text + nameBytes, jsonBytes);
    return ValidUtf8(output.name) && ValidJson(output.json);
}

} // namespace

struct UiCall::Impl {
    UiHandle handle{};
    std::uint32_t callId{};
    std::string method;
    std::string dataJson;
    mutable std::mutex mutex;
    bool cancelled{};
    bool completed{};
    bool replyPending{};
    std::function<wire::Error(bool, std::string_view, ResponseCallback)> reply;
};

struct UiClient::Impl : std::enable_shared_from_this<UiClient::Impl> {
    explicit Impl(Client& value) : client(&value) {}

    std::mutex clientMutex;
    Client* client{};
    std::uint64_t lifetimeObserver{};
    std::uint64_t disconnectObserver{};
    bool subscriptionClaimed{};
    bool unsubscribePending{};
    std::atomic_bool active{};
    std::mutex mutex;
    std::unordered_map<std::string, CallHandler> callHandlers;
    std::unordered_map<std::string, MessageHandler> messageHandlers;
    std::unordered_map<std::uint64_t, std::function<void()>> pendingCalls;
    ReadyHandler readyHandler;
    ClosedHandler closedHandler;
    BoundsHandler boundsHandler;
    FocusHandler focusHandler;
    ErrorHandler errorHandler;

    wire::Error Send(Request request) {
        std::lock_guard lock(clientMutex);
        return client ? client->Send(std::move(request)) : wire::Error::Disconnected;
    }

    void CancelPendingCalls() {
        std::vector<std::function<void()>> cancellations;
        {
            std::lock_guard lock(mutex);
            for (auto& [key, cancel] : pendingCalls)
                cancellations.push_back(std::move(cancel));
            pendingCalls.clear();
        }
        for (auto& cancel : cancellations)
            if (cancel) cancel();
    }

    void CancelPendingCalls(UiHandle handle) {
        std::vector<std::function<void()>> cancellations;
        {
            std::lock_guard lock(mutex);
            for (auto iterator = pendingCalls.begin(); iterator != pendingCalls.end();) {
                if (static_cast<UiHandle>(iterator->first >> 32U) != handle) {
                    ++iterator;
                    continue;
                }
                cancellations.push_back(std::move(iterator->second));
                iterator = pendingCalls.erase(iterator);
            }
        }
        for (auto& cancel : cancellations)
            if (cancel) cancel();
    }

    void InvalidateClient() {
        {
            std::lock_guard lock(clientMutex);
            client = nullptr;
            lifetimeObserver = 0;
            disconnectObserver = 0;
            subscriptionClaimed = false;
            unsubscribePending = false;
        }
        active.store(false, std::memory_order_release);
        CancelPendingCalls();
    }

    void HandleDisconnect() {
        {
            std::lock_guard lock(clientMutex);
            subscriptionClaimed = false;
            unsubscribePending = false;
        }
        active.store(false, std::memory_order_release);
        CancelPendingCalls();
    }

    void DetachClient() {
        std::lock_guard lock(clientMutex);
        if (!client)
            return;
        if (subscriptionClaimed && !unsubscribePending) {
            client->ReleaseExclusiveSubscription(wire::ServiceId::Ui);
            subscriptionClaimed = false;
        }
        client->RemoveLifetimeObserver(lifetimeObserver);
        client->RemoveDisconnectObserver(disconnectObserver);
        lifetimeObserver = 0;
        disconnectObserver = 0;
        client = nullptr;
    }

    wire::Error SendReply(UiHandle handle, std::uint32_t callId, bool success,
                          std::string_view json, ResponseCallback callback = {}) {
        if (!ValidJson(json))
            return json.size() > wire::kMaximumUiJsonBytes ? wire::Error::TooLarge
                                                           : wire::Error::InvalidArgument;
        wire::UiReplyHeader header{};
        header.handle = handle;
        header.callId = callId;
        header.jsonBytes = static_cast<std::uint32_t>(json.size());
        header.success = success ? 1 : 0;
        std::vector<std::byte> payload;
        payload.reserve(sizeof(header) + json.size());
        Append(payload, header);
        AppendText(payload, json);
        std::lock_guard lock(mutex);
        if (!active.load(std::memory_order_acquire))
            return wire::Error::Disconnected;
        if (!pendingCalls.contains(CallKey(handle, callId)))
            return wire::Error::Cancelled;
        if (!callback) {
            const auto result = Send({wire::ServiceId::Ui,
                static_cast<std::uint16_t>(wire::UiOperation::Reply), std::move(payload), {}});
            if (result == wire::Error::Ok)
                pendingCalls.erase(CallKey(handle, callId));
            return result;
        }

        const auto key = CallKey(handle, callId);
        const std::weak_ptr weak = weak_from_this();
        auto acknowledged = [weak, key, callback = std::move(callback)](
                                wire::Status status, std::span<const std::byte> response) mutable {
            if (const auto self = weak.lock()) {
                if (status != wire::Status::Busy && status != wire::Status::TimedOut &&
                    status != wire::Status::IoError) {
                    std::lock_guard callLock(self->mutex);
                    self->pendingCalls.erase(key);
                }
            }
            if (callback)
                callback(status, response);
        };
        const auto result = Send({wire::ServiceId::Ui,
            static_cast<std::uint16_t>(wire::UiOperation::Reply), std::move(payload),
            std::move(acknowledged)});
        if (result != wire::Error::Ok && result != wire::Error::Busy &&
            result != wire::Error::Unavailable && result != wire::Error::TimedOut &&
            result != wire::Error::IoError)
            pendingCalls.erase(CallKey(handle, callId));
        return result;
    }

    void ProtocolError(UiHandle handle, std::string_view detail = "\"invalid UI event\"") {
        ErrorHandler handler;
        {
            std::lock_guard lock(mutex);
            handler = errorHandler;
        }
        if (handler)
            handler(handle, detail);
    }

    void HandleEvent(std::uint16_t operation, std::span<const std::byte> payload) {
        if (!active.load(std::memory_order_acquire))
            return;
        switch (static_cast<wire::UiEvent>(operation)) {
        case wire::UiEvent::Ready:
        case wire::UiEvent::Error: {
            DecodedMessage message;
            if (!DecodeMessage(payload, message) || message.header.handle.get() == 0 ||
                message.header.callId.get() != 0 || !message.name.empty()) {
                ProtocolError(0);
                return;
            }
            if (static_cast<wire::UiEvent>(operation) == wire::UiEvent::Ready) {
                ReadyHandler handler;
                { std::lock_guard lock(mutex); handler = readyHandler; }
                if (handler) handler(message.header.handle.get(), message.json);
            } else {
                ErrorHandler handler;
                { std::lock_guard lock(mutex); handler = errorHandler; }
                if (handler) handler(message.header.handle.get(), message.json);
            }
            return;
        }
        case wire::UiEvent::Closed: {
            wire::UiClosedEvent event{};
            if (payload.size() != sizeof(event)) { ProtocolError(0); return; }
            std::memcpy(&event, payload.data(), sizeof(event));
            if (event.handle.get() == 0 || event.reason > static_cast<std::uint8_t>(wire::UiCloseReason::InternalError) ||
                event.reserved != std::array<std::byte, 3>{}) { ProtocolError(0); return; }
            ClosedHandler handler;
            std::vector<std::function<void()>> cancellations;
            {
                std::lock_guard lock(mutex);
                handler = closedHandler;
                const auto prefix = static_cast<std::uint64_t>(event.handle.get()) << 32U;
                for (auto iterator = pendingCalls.begin(); iterator != pendingCalls.end();) {
                    if ((iterator->first & 0xffffffff00000000ULL) != prefix) {
                        ++iterator;
                        continue;
                    }
                    cancellations.push_back(std::move(iterator->second));
                    iterator = pendingCalls.erase(iterator);
                }
            }
            for (auto& cancel : cancellations) if (cancel) cancel();
            if (handler) handler(event.handle.get(), static_cast<UiCloseReason>(event.reason));
            return;
        }
        case wire::UiEvent::Call:
        case wire::UiEvent::Message: {
            DecodedMessage message;
            const bool call = static_cast<wire::UiEvent>(operation) == wire::UiEvent::Call;
            if (!DecodeMessage(payload, message) || message.header.handle.get() == 0 ||
                !ValidName(message.name) || (call ? message.header.callId.get() == 0
                                                  : message.header.callId.get() != 0)) {
                ProtocolError(0);
                return;
            }
            if (!call) {
                MessageHandler handler;
                { const std::lock_guard lock(mutex); const auto found = messageHandlers.find(message.name);
                  if (found != messageHandlers.end()) handler = found->second; }
                if (handler) handler({message.header.handle.get(), std::move(message.name),
                                      std::move(message.json)});
                return;
            }
            auto callState = std::make_shared<UiCall::Impl>();
            callState->handle = message.header.handle.get();
            callState->callId = message.header.callId.get();
            callState->method = std::move(message.name);
            callState->dataJson = std::move(message.json);
            const auto key = CallKey(callState->handle, callState->callId);
            const std::weak_ptr weakSelf = weak_from_this();
            callState->reply = [weakSelf, handle = callState->handle, callId = callState->callId]
                (bool success, std::string_view json, ResponseCallback callback) {
                    const auto self = weakSelf.lock();
                    return self ? self->SendReply(handle, callId, success, json,
                                                  std::move(callback))
                                : wire::Error::Disconnected;
                };
            CallHandler handler;
            bool duplicate{};
            bool overloaded{};
            {
                std::lock_guard lock(mutex);
                duplicate = pendingCalls.contains(key);
                overloaded = !duplicate && pendingCalls.size() >= kMaximumPendingUiCalls;
                if (!duplicate && !overloaded) {
                    const std::weak_ptr weakCall = callState;
                    pendingCalls.emplace(key, [weakCall] {
                        if (const auto state = weakCall.lock()) {
                            std::lock_guard callLock(state->mutex);
                            if (!state->completed)
                                state->cancelled = true;
                        }
                    });
                    const auto found = callHandlers.find(callState->method);
                    if (found != callHandlers.end()) handler = found->second;
                }
            }
            if (duplicate) { ProtocolError(callState->handle); return; }
            if (overloaded) {
                // A peer that exceeds the bounded call set invalidates the
                // in-flight set. Cancelling it here guarantees recovery even
                // when the subsequent best-effort view close is backpressured.
                CancelPendingCalls(callState->handle);
                ProtocolError(callState->handle);
                return;
            }
            UiCall uiCall(callState);
            if (!handler) {
                (void)uiCall.Reject("METHOD_NOT_FOUND", "No WPS handler is registered for this method");
                return;
            }
            try { handler(uiCall); }
            catch (...) { (void)uiCall.Reject("INTERNAL_ERROR", "The WPS handler failed"); }
            return;
        }
        case wire::UiEvent::Cancel: {
            wire::UiMessageHeader event{};
            if (payload.size() != sizeof(event)) { ProtocolError(0); return; }
            std::memcpy(&event, payload.data(), sizeof(event));
            if (!event.handle.get() || !event.callId.get() || event.nameBytes.get() ||
                event.jsonBytes.get() || event.flags.get()) { ProtocolError(0); return; }
            std::function<void()> cancel;
            {
                std::lock_guard lock(mutex);
                const auto found = pendingCalls.find(CallKey(event.handle.get(), event.callId.get()));
                if (found != pendingCalls.end()) {
                    cancel = std::move(found->second);
                    pendingCalls.erase(found);
                }
            }
            if (cancel) cancel();
            return;
        }
        case wire::UiEvent::BoundsChanged: {
            wire::UiBoundsEvent event{};
            if (payload.size() != sizeof(event)) { ProtocolError(0); return; }
            std::memcpy(&event, payload.data(), sizeof(event));
            if (!event.handle.get() || event.width.get() <= 0 || event.height.get() <= 0) { ProtocolError(0); return; }
            BoundsHandler handler;
            { std::lock_guard lock(mutex); handler = boundsHandler; }
            if (handler) handler(event.handle.get(), {event.x.get(), event.y.get(), event.width.get(), event.height.get()});
            return;
        }
        case wire::UiEvent::FocusChanged: {
            wire::UiFocusEvent event{};
            if (payload.size() != sizeof(event)) { ProtocolError(0); return; }
            std::memcpy(&event, payload.data(), sizeof(event));
            if (!event.handle.get() || event.focused > 1 || event.reserved != std::array<std::byte, 3>{}) {
                ProtocolError(0); return;
            }
            FocusHandler handler;
            { std::lock_guard lock(mutex); handler = focusHandler; }
            if (handler) handler(event.handle.get(), event.focused != 0);
            return;
        }
        default:
            ProtocolError(0);
        }
    }
};

UiHandle UiCall::Handle() const noexcept { return impl_ ? impl_->handle : 0; }
std::uint32_t UiCall::CallId() const noexcept { return impl_ ? impl_->callId : 0; }
std::string_view UiCall::Method() const noexcept { return impl_ ? impl_->method : std::string_view{}; }
std::string_view UiCall::DataJson() const noexcept { return impl_ ? impl_->dataJson : std::string_view{}; }
bool UiCall::IsCancelled() const noexcept {
    if (!impl_)
        return true;
    std::lock_guard lock(impl_->mutex);
    return impl_->cancelled;
}
UiCall::operator bool() const noexcept { return impl_ != nullptr; }

wire::Error UiCall::Resolve(std::string_view json) {
    if (!impl_ || !ValidJson(json))
        return json.size() > wire::kMaximumUiJsonBytes ? wire::Error::TooLarge
                                                       : wire::Error::InvalidArgument;
    std::lock_guard lock(impl_->mutex);
    if (impl_->completed || impl_->replyPending) return wire::Error::Busy;
    if (impl_->cancelled) return wire::Error::Cancelled;
    const auto result = impl_->reply(true, json, {});
    if (result == wire::Error::Ok) impl_->completed = true;
    return result;
}

wire::Error UiCall::Reject(std::string_view code, std::string_view message,
                           std::string_view detailsJson) {
    if (!impl_ || !ValidName(code) || !ValidUtf8(message) || message.size() > 4096 ||
        !ValidJson(detailsJson)) return wire::Error::InvalidArgument;
    std::string json = "{\"code\":" + EscapeJson(code) + ",\"message\":" +
        EscapeJson(message) + ",\"details\":" + std::string(detailsJson) + "}";
    if (json.size() > wire::kMaximumUiJsonBytes) return wire::Error::TooLarge;
    std::lock_guard lock(impl_->mutex);
    if (impl_->completed || impl_->replyPending) return wire::Error::Busy;
    if (impl_->cancelled) return wire::Error::Cancelled;
    const auto result = impl_->reply(false, json, {});
    if (result == wire::Error::Ok) impl_->completed = true;
    return result;
}

wire::Error UiCall::ResolveAcknowledged(std::string_view json, ResponseCallback callback) {
    if (!impl_ || !callback || !ValidJson(json))
        return json.size() > wire::kMaximumUiJsonBytes ? wire::Error::TooLarge
                                                       : wire::Error::InvalidArgument;
    std::lock_guard lock(impl_->mutex);
    if (impl_->completed || impl_->replyPending) return wire::Error::Busy;
    if (impl_->cancelled) return wire::Error::Cancelled;
    const std::weak_ptr weak = impl_;
    auto acknowledged = [weak, callback = std::move(callback)](
                            wire::Status status, std::span<const std::byte> response) mutable {
        if (const auto state = weak.lock()) {
            std::lock_guard callLock(state->mutex);
            state->replyPending = false;
            if (status == wire::Status::Ok)
                state->completed = true;
            else if (status != wire::Status::Busy && status != wire::Status::TimedOut &&
                     status != wire::Status::IoError)
                state->cancelled = true;
        }
        if (callback)
            callback(status, response);
    };
    const auto result = impl_->reply(true, json, std::move(acknowledged));
    if (result == wire::Error::Ok) impl_->replyPending = true;
    return result;
}

wire::Error UiCall::RejectAcknowledged(std::string_view code, std::string_view message,
                                       std::string_view detailsJson, ResponseCallback callback) {
    if (!impl_ || !callback || !ValidName(code) || !ValidUtf8(message) || message.size() > 4096 ||
        !ValidJson(detailsJson)) return wire::Error::InvalidArgument;
    std::string json = "{\"code\":" + EscapeJson(code) + ",\"message\":" +
        EscapeJson(message) + ",\"details\":" + std::string(detailsJson) + "}";
    if (json.size() > wire::kMaximumUiJsonBytes) return wire::Error::TooLarge;
    std::lock_guard lock(impl_->mutex);
    if (impl_->completed || impl_->replyPending) return wire::Error::Busy;
    if (impl_->cancelled) return wire::Error::Cancelled;
    const std::weak_ptr weak = impl_;
    auto acknowledged = [weak, callback = std::move(callback)](
                            wire::Status status, std::span<const std::byte> response) mutable {
        if (const auto state = weak.lock()) {
            std::lock_guard callLock(state->mutex);
            state->replyPending = false;
            if (status == wire::Status::Ok)
                state->completed = true;
            else if (status != wire::Status::Busy && status != wire::Status::TimedOut &&
                     status != wire::Status::IoError)
                state->cancelled = true;
        }
        if (callback)
            callback(status, response);
    };
    const auto result = impl_->reply(false, json, std::move(acknowledged));
    if (result == wire::Error::Ok) impl_->replyPending = true;
    return result;
}

UiClient::UiClient(Client& client) : impl_(std::make_shared<Impl>(client)) {
    const std::weak_ptr weak = impl_;
    impl_->lifetimeObserver = client.AddLifetimeObserver([weak] {
        if (const auto state = weak.lock())
            state->InvalidateClient();
    });
    impl_->disconnectObserver = client.AddDisconnectObserver([weak] {
        if (const auto state = weak.lock())
            state->HandleDisconnect();
    });
}
UiClient::~UiClient() {
    Shutdown();
    impl_->DetachClient();
}

wire::Error UiClient::Initialize() {
    bool expected{};
    if (!impl_->active.compare_exchange_strong(expected, true)) return wire::Error::Busy;
    const std::weak_ptr weak = impl_;
    wire::Error result{};
    {
        std::lock_guard lock(impl_->clientMutex);
        if (!impl_->client) {
            result = wire::Error::Disconnected;
        } else if (!impl_->client->ClaimExclusiveSubscription(wire::ServiceId::Ui)) {
            result = wire::Error::Busy;
        } else {
            impl_->subscriptionClaimed = true;
            result = impl_->client->Subscribe(wire::ServiceId::Ui,
                [weak](std::uint16_t operation, std::span<const std::byte> payload) {
                    if (const auto state = weak.lock()) state->HandleEvent(operation, payload);
                });
            if (result != wire::Error::Ok) {
                impl_->client->ReleaseExclusiveSubscription(wire::ServiceId::Ui);
                impl_->subscriptionClaimed = false;
            }
        }
    }
    if (result != wire::Error::Ok) impl_->active.store(false, std::memory_order_release);
    return result;
}

void UiClient::Shutdown() {
    if (!impl_)
        return;
    if (impl_->active.exchange(false))
        impl_->CancelPendingCalls();
    std::lock_guard lock(impl_->clientMutex);
    if (!impl_->client || !impl_->subscriptionClaimed || impl_->unsubscribePending)
        return;
    if (!impl_->client->IsConnected()) {
        impl_->client->ReleaseExclusiveSubscription(wire::ServiceId::Ui);
        impl_->subscriptionClaimed = false;
        return;
    }
    const auto self = impl_;
    const auto result = impl_->client->UnsubscribeExclusive(wire::ServiceId::Ui,
        [self](wire::Status, std::span<const std::byte>) {
            std::lock_guard clientLock(self->clientMutex);
            self->subscriptionClaimed = false;
            self->unsubscribePending = false;
        });
    if (result == wire::Error::Ok) {
        impl_->unsubscribePending = true;
    } else if (result == wire::Error::Disconnected) {
        impl_->client->ReleaseExclusiveSubscription(wire::ServiceId::Ui);
        impl_->subscriptionClaimed = false;
    }
}

wire::Error UiClient::Open(std::string_view viewId, const UiOpenOptions& options, OpenCallback callback) {
    if (!impl_->active.load() || !ValidName(viewId) || !ValidJson(options.contextJson, wire::kMaximumUiContextBytes) ||
        options.width < 0 || options.height < 0 || (options.width == 0) != (options.height == 0) ||
        static_cast<std::uint8_t>(options.mode) > static_cast<std::uint8_t>(UiMode::Overlay) ||
        static_cast<std::uint8_t>(options.surface) > static_cast<std::uint8_t>(UiSurface::Drc))
        return wire::Error::InvalidArgument;
    wire::UiCreateRequestHeader header{};
    header.viewBytes = static_cast<std::uint32_t>(viewId.size());
    header.contextBytes = static_cast<std::uint32_t>(options.contextJson.size());
    header.width = options.width;
    header.height = options.height;
    header.mode = static_cast<std::uint8_t>(options.mode);
    header.surface = static_cast<std::uint8_t>(options.surface);
    header.visible = options.visible ? 1 : 0;
    header.interactive = options.interactive ? 1 : 0;
    std::vector<std::byte> payload;
    payload.reserve(sizeof(header) + viewId.size() + options.contextJson.size());
    Append(payload, header); AppendText(payload, viewId); AppendText(payload, options.contextJson);
    return impl_->Send({wire::ServiceId::Ui, static_cast<std::uint16_t>(wire::UiOperation::Create),
        std::move(payload), [callback = std::move(callback)](wire::Status status, std::span<const std::byte> response) {
            UiOpenResult result{status, 0};
            if (status == wire::Status::Ok) {
                wire::UiCreateResponse decoded{};
                if (response.size() != sizeof(decoded)) result.status = wire::Status::ProtocolError;
                else { std::memcpy(&decoded, response.data(), sizeof(decoded)); result.handle = decoded.handle.get();
                       if (!result.handle) result.status = wire::Status::ProtocolError; }
            }
            if (callback) callback(result);
        }});
}

wire::Error UiClient::Close(UiHandle handle, ResponseCallback callback) {
    if (!impl_->active.load()) return wire::Error::Disconnected;
    if (!handle) return wire::Error::InvalidArgument;
    wire::UiHandleRequest request{}; request.handle = handle;
    std::vector<std::byte> payload; Append(payload, request);
    return impl_->Send({wire::ServiceId::Ui, static_cast<std::uint16_t>(wire::UiOperation::Close),
                                std::move(payload), std::move(callback)});
}

wire::Error UiClient::Emit(UiHandle handle, std::string_view event, std::string_view json,
                          ResponseCallback callback) {
    if (!impl_->active.load()) return wire::Error::Disconnected;
    if (!handle || !ValidName(event) || !ValidJson(json)) return wire::Error::InvalidArgument;
    wire::UiMessageHeader header{}; header.handle = handle; header.nameBytes = static_cast<std::uint32_t>(event.size());
    header.jsonBytes = static_cast<std::uint32_t>(json.size());
    std::vector<std::byte> payload; payload.reserve(sizeof(header) + event.size() + json.size());
    Append(payload, header); AppendText(payload, event); AppendText(payload, json);
    return impl_->Send({wire::ServiceId::Ui, static_cast<std::uint16_t>(wire::UiOperation::Emit),
                                std::move(payload), std::move(callback)});
}

wire::Error UiClient::SetVisible(UiHandle handle, bool visible, ResponseCallback callback) {
    if (!impl_->active.load()) return wire::Error::Disconnected;
    if (!handle) return wire::Error::InvalidArgument;
    wire::UiVisibleRequest request{}; request.handle = handle; request.visible = visible ? 1 : 0;
    std::vector<std::byte> payload; Append(payload, request);
    return impl_->Send({wire::ServiceId::Ui, static_cast<std::uint16_t>(wire::UiOperation::SetVisible),
                                std::move(payload), std::move(callback)});
}

wire::Error UiClient::SetBounds(UiHandle handle, const UiBounds& bounds, ResponseCallback callback) {
    if (!impl_->active.load()) return wire::Error::Disconnected;
    if (!handle || bounds.width <= 0 || bounds.height <= 0) return wire::Error::InvalidArgument;
    wire::UiBoundsRequest request{}; request.handle = handle; request.x = bounds.x; request.y = bounds.y;
    request.width = bounds.width; request.height = bounds.height;
    std::vector<std::byte> payload; Append(payload, request);
    return impl_->Send({wire::ServiceId::Ui, static_cast<std::uint16_t>(wire::UiOperation::SetBounds),
                                std::move(payload), std::move(callback)});
}

wire::Error UiClient::Focus(UiHandle handle, ResponseCallback callback) {
    if (!impl_->active.load()) return wire::Error::Disconnected;
    if (!handle) return wire::Error::InvalidArgument;
    wire::UiHandleRequest request{}; request.handle = handle;
    std::vector<std::byte> payload; Append(payload, request);
    return impl_->Send({wire::ServiceId::Ui, static_cast<std::uint16_t>(wire::UiOperation::Focus),
                                std::move(payload), std::move(callback)});
}

wire::Error UiClient::SetTitle(UiHandle handle, std::string_view title, ResponseCallback callback) {
    if (!impl_->active.load()) return wire::Error::Disconnected;
    if (!handle || title.empty() || title.size() > 256 || !ValidUtf8(title)) return wire::Error::InvalidArgument;
    wire::UiTitleRequestHeader header{}; header.handle = handle; header.titleBytes = static_cast<std::uint32_t>(title.size());
    std::vector<std::byte> payload; payload.reserve(sizeof(header) + title.size()); Append(payload, header); AppendText(payload, title);
    return impl_->Send({wire::ServiceId::Ui, static_cast<std::uint16_t>(wire::UiOperation::SetTitle),
                                std::move(payload), std::move(callback)});
}

wire::Error UiClient::SetInteractive(UiHandle handle, bool interactive, ResponseCallback callback) {
    if (!impl_->active.load()) return wire::Error::Disconnected;
    if (!handle) return wire::Error::InvalidArgument;
    wire::UiInteractiveRequest request{}; request.handle = handle; request.interactive = interactive ? 1 : 0;
    std::vector<std::byte> payload; Append(payload, request);
    return impl_->Send({wire::ServiceId::Ui, static_cast<std::uint16_t>(wire::UiOperation::SetInteractive),
                                std::move(payload), std::move(callback)});
}

wire::Error UiClient::OnCall(std::string_view method, CallHandler handler) {
    if (!ValidName(method) || !handler) return wire::Error::InvalidArgument;
    std::lock_guard lock(impl_->mutex); impl_->callHandlers[std::string(method)] = std::move(handler);
    return wire::Error::Ok;
}
wire::Error UiClient::OnMessage(std::string_view event, MessageHandler handler) {
    if (!ValidName(event) || !handler) return wire::Error::InvalidArgument;
    std::lock_guard lock(impl_->mutex); impl_->messageHandlers[std::string(event)] = std::move(handler);
    return wire::Error::Ok;
}
void UiClient::OnReady(ReadyHandler handler) { std::lock_guard lock(impl_->mutex); impl_->readyHandler = std::move(handler); }
void UiClient::OnClosed(ClosedHandler handler) { std::lock_guard lock(impl_->mutex); impl_->closedHandler = std::move(handler); }
void UiClient::OnBoundsChanged(BoundsHandler handler) { std::lock_guard lock(impl_->mutex); impl_->boundsHandler = std::move(handler); }
void UiClient::OnFocusChanged(FocusHandler handler) { std::lock_guard lock(impl_->mutex); impl_->focusHandler = std::move(handler); }
void UiClient::OnError(ErrorHandler handler) { std::lock_guard lock(impl_->mutex); impl_->errorHandler = std::move(handler); }

} // namespace cemuextend::guest
