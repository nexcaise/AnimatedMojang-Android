#pragma once

// Typed publish/subscribe event bus.
//
// The dispatcher lives inside libminsa.so, so every mod that links Minsa shares one bus (the global
// bus) even when each mod is a separate shared library. Listeners run in priority order, events can
// be cancelled, and listeners may subscribe, unsubscribe and emit from inside a handler.
//
//   struct PlayerJoin : minsa::event::Cancellable { int id; };
//
//   auto listener = minsa::event::subscribe<PlayerJoin>([](PlayerJoin& e) {
//       if (e.id < 0) e.cancel();
//   });                                     // unsubscribes when `listener` is destroyed
//
//   PlayerJoin event{.id = 7};
//   minsa::event::emit(event);
//
// Events are matched by exact type. Across shared libraries the type is identified by a hash of its
// compiler-generated name; define `static constexpr const char* eventName = "mod.Name";` in an event
// to pin the identity explicitly.

#include "minsa/api/event/Cancellable.h"
#include "minsa/api/event/EventPriority.h"
#include "minsa/api/utils/HashUtils.h"

namespace minsa::event {

using TypeId     = uint64;
using ListenerId = uint64;
using BusId      = uint64;

inline constexpr ListenerId InvalidListener = 0;
inline constexpr BusId      GlobalBus       = 0;

/// Type-erased listener entry points. `destroy` runs when the listener is removed (never at library
/// unload, where the owning module may already be gone).
struct ListenerOps {
    void (*invoke)(void* context, void* event);
    void (*destroy)(void* context);
};

struct Options {
    EventPriority priority         = EventPriority::Normal;
    bool          receiveCancelled = false;   // also receive events that an earlier listener cancelled
    void const*   owner            = nullptr; // optional tag for unsubscribeOwner()
};

// --- Core (exported) -----------------------------------------------------------------------------

MINSA_NDAPI BusId createBus();
MINSA_API bool    destroyBus(BusId bus);

/// Takes ownership of `context` (released through ops.destroy) only when a valid id is returned.
MINSA_NDAPI ListenerId subscribeRaw(
    BusId              bus,
    TypeId             type,
    ListenerOps const& ops,
    void*              context,
    int                priority,
    bool               receiveCancelled,
    void const*        owner
);
MINSA_API bool unsubscribe(ListenerId listener);
MINSA_API std::size_t unsubscribeOwner(void const* owner);

/// Returns the number of listeners that were invoked. `cancelFlag`, when not null, points at the
/// event's cancelled flag and is re-read before every listener.
MINSA_API std::size_t emitRaw(BusId bus, TypeId type, void* event, bool const* cancelFlag);
MINSA_NDAPI std::size_t listenerCount(BusId bus, TypeId type);

// --- Typed front end (header only) -----------------------------------------------------------------

namespace detail {

template <class E>
constexpr std::string_view typeName() noexcept {
    return __PRETTY_FUNCTION__;
}

template <class E>
concept HasEventName = requires { std::string_view(E::eventName); };

} // namespace detail

template <class E>
[[nodiscard]] constexpr TypeId typeIdOf() noexcept {
    if constexpr (detail::HasEventName<E>) return utils::fnv1a64(std::string_view(E::eventName));
    else return utils::fnv1a64(detail::typeName<E>());
}

/// Move-only RAII subscription.
class Listener {
public:
    Listener() = default;
    explicit Listener(ListenerId id) noexcept : mId(id) {}
    Listener(Listener const&)            = delete;
    Listener& operator=(Listener const&) = delete;
    Listener(Listener&& other) noexcept : mId(std::exchange(other.mId, InvalidListener)) {}
    Listener& operator=(Listener&& other) noexcept {
        if (this != &other) {
            reset();
            mId = std::exchange(other.mId, InvalidListener);
        }
        return *this;
    }
    ~Listener() { reset(); }

    [[nodiscard]] ListenerId id() const noexcept { return mId; }
    [[nodiscard]] explicit   operator bool() const noexcept { return mId != InvalidListener; }

    void reset() noexcept {
        if (mId != InvalidListener) unsubscribe(mId);
        mId = InvalidListener;
    }

    /// Keeps the subscription alive for the lifetime of the bus and returns its id.
    ListenerId release() noexcept { return std::exchange(mId, InvalidListener); }

private:
    ListenerId mId = InvalidListener;
};

template <class E, class F>
    requires std::invocable<std::decay_t<F>&, E&>
[[nodiscard]] Listener subscribeOn(BusId bus, F&& handler, Options options = {}) {
    using Fn                             = std::decay_t<F>;
    auto*                        context = new Fn(std::forward<F>(handler));
    static constexpr ListenerOps ops{
        [](void* ctx, void* event) { (*static_cast<Fn*>(ctx))(*static_cast<E*>(event)); },
        [](void* ctx) { delete static_cast<Fn*>(ctx); },
    };
    ListenerId const id = subscribeRaw(
        bus,
        typeIdOf<E>(),
        ops,
        context,
        static_cast<int>(options.priority),
        options.receiveCancelled,
        options.owner
    );
    if (id == InvalidListener) delete context;
    return Listener(id);
}

template <class E>
std::size_t emitOn(BusId bus, E& event) {
    static_assert(!std::is_const_v<E>, "events are passed to listeners by mutable reference");
    bool const* flag = nullptr;
    if constexpr (std::is_base_of_v<Cancellable, E>) flag = static_cast<Cancellable const&>(event).cancelFlag();
    return emitRaw(bus, typeIdOf<E>(), std::addressof(event), flag);
}

template <class E>
    requires(!std::is_lvalue_reference_v<E>)
std::size_t emitOn(BusId bus, E&& event) {
    E& ref = event;
    return emitOn<std::remove_cvref_t<E>>(bus, ref);
}

template <class E>
[[nodiscard]] std::size_t listenerCountOn(BusId bus) {
    return listenerCount(bus, typeIdOf<E>());
}

// Global bus shortcuts.
template <class E, class F>
[[nodiscard]] Listener subscribe(F&& handler, Options options = {}) {
    return subscribeOn<E>(GlobalBus, std::forward<F>(handler), options);
}

template <class E>
std::size_t emit(E& event) {
    return emitOn<E>(GlobalBus, event);
}

template <class E>
    requires(!std::is_lvalue_reference_v<E>)
std::size_t emit(E&& event) {
    E& ref = event;
    return emitOn<std::remove_cvref_t<E>>(GlobalBus, ref);
}

/// Instance-style bus. Default constructed it owns a private bus; EventBus::global() views the shared one.
class EventBus {
public:
    EventBus() : mBus(createBus()), mOwned(true) {}
    EventBus(EventBus const&)            = delete;
    EventBus& operator=(EventBus const&) = delete;
    EventBus(EventBus&& other) noexcept
    : mBus(std::exchange(other.mBus, GlobalBus)),
      mOwned(std::exchange(other.mOwned, false)) {}
    EventBus& operator=(EventBus&& other) noexcept {
        if (this != &other) {
            release();
            mBus   = std::exchange(other.mBus, GlobalBus);
            mOwned = std::exchange(other.mOwned, false);
        }
        return *this;
    }
    ~EventBus() { release(); }

    [[nodiscard]] static EventBus global() noexcept { return EventBus(GlobalBus, false); }
    [[nodiscard]] BusId           id() const noexcept { return mBus; }

    template <class E, class F>
    [[nodiscard]] Listener subscribe(F&& handler, Options options = {}) const {
        return subscribeOn<E>(mBus, std::forward<F>(handler), options);
    }

    template <class E>
    std::size_t emit(E&& event) const {
        if constexpr (std::is_lvalue_reference_v<E>) return emitOn<std::remove_cvref_t<E>>(mBus, event);
        else return emitOn<E>(mBus, std::forward<E>(event));
    }

    template <class E>
    [[nodiscard]] std::size_t listenerCount() const {
        return listenerCountOn<E>(mBus);
    }

private:
    EventBus(BusId bus, bool owned) noexcept : mBus(bus), mOwned(owned) {}

    void release() noexcept {
        if (mOwned) destroyBus(mBus);
        mOwned = false;
    }

    BusId mBus   = GlobalBus;
    bool  mOwned = false;
};

} // namespace minsa::event
