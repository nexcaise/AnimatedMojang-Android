#pragma once

// Inline / PLT / GOT hooks and the declarative hook macros.
//
//   MINSA_AUTO_STATIC_HOOK(OpenHook, HookPriority::Normal, minsa::memory::symbol("open").in("libc.so"), int,
//                          const char* path, int flags) {
//       return origin(path, flags);
//   }
//
// IDENTIFIER (what to hook) can be any of
//   - a function or member function pointer       &Foo::bar
//   - a byte signature                            minsa::memory::signature("FD 7B BF A9 ?? ?? ?? 94")
//   - several signatures, tried in order          minsa::memory::signatures("sigA", "sigB")
//   - an exported symbol                          minsa::memory::symbol("_ZN3Foo3barEv")
//   - a vtable slot                               minsa::memory::vtableSlot("_ZTV3Foo", 3)
//   - an absolute address                         uintptr_t / void*
// Signatures, symbols and vtable slots are looked up in the module given with `.in("lib.so")`, or in
// minsa::memory::defaultModule() (libc.so) when none is given.
//
// The `AUTO` variants install the hook when the defining library is loaded and remove it when it is
// unloaded. The others expose `Name::hook()` / `Name::unhook()` for manual control. Inside the detour
// `origin(...)` calls the next hook in the chain, or the original function.
//
// Every MINSA_* macro has an LL_* spelling that matches LeviLamina; define MINSA_NO_LL_MACROS to skip
// the aliases.

#include "minsa/api/memory/Memory.h"
#include "minsa/api/memory/Signature.h"
#include "minsa/api/memory/Symbol.h"
#include "minsa/api/memory/VTable.h"

namespace minsa::memory {

/// Lower values run earlier in the hook chain.
enum class HookPriority : int {
    Highest = 0,
    High    = 100,
    Normal  = 200,
    Low     = 300,
    Lowest  = 400,
};

/// Installs `detour` on `target`. `*original` receives the function that continues the chain (the next
/// detour, or a trampoline to the original code). Returns 0 on success, -1 on failure.
MINSA_API int
hook(Address target, Address detour, Address* original = nullptr, HookPriority priority = HookPriority::Normal);

MINSA_API bool unhook(Address target, Address detour);
MINSA_API bool unhookAll(Address target);

/// Rewrites the PLT slots of `module` that import `symbol`. `module` is the *importing* library, not
/// the one that defines the symbol. Lazy PLT entries must be resolved first (call the function once).
MINSA_API bool
hookPLT(std::string_view module, std::string_view symbol, Address replacement, Address* original = nullptr);
MINSA_API bool unhookPLT(std::string_view module, std::string_view symbol);

/// Like hookPLT() but also rewrites GOT (`GLOB_DAT`) relocations.
MINSA_API bool
hookGOT(std::string_view module, std::string_view symbol, Address replacement, Address* original = nullptr);
MINSA_API bool unhookGOT(std::string_view module, std::string_view symbol);

/// Removes whichever hook patched `address`.
MINSA_API bool removeHook(Address address);

namespace detail {
MINSA_API void reportHookFailure(std::string_view hookName, std::string_view reason);
}

// --- Macro support -------------------------------------------------------------------------------

/// Empty base of hooks that do not belong to a game class.
struct Hook {};

template <class T>
struct IsConstMemberFun : std::false_type {};
template <class T, class Ret, class... Args>
struct IsConstMemberFun<Ret (T::*)(Args...) const> : std::true_type {};

template <class T>
struct AddConstAtMemberFun {
    using type = T;
};
template <class T, class Ret, class... Args>
struct AddConstAtMemberFun<Ret (T::*)(Args...)> {
    using type = Ret (T::*)(Args...) const;
};

/// `T`, made const-qualified when the hooked function (identified by `U`) is a const member function.
template <class T, class U>
using AddConstIfOriginIs = std::conditional_t<IsConstMemberFun<U>::value, typename AddConstAtMemberFun<T>::type, T>;

template <class T>
concept FuncPtrType = std::is_function_v<std::remove_pointer_t<T>> || std::is_member_function_pointer_v<T>;

template <class T>
concept ResolvableIdentifier = requires(T const& identifier) {
    { identifier.resolve() } -> std::same_as<FuncPtr>;
};

template <FuncPtrType T>
[[nodiscard]] FuncPtr resolveIdentifier(T identifier) noexcept {
    if constexpr (std::is_member_function_pointer_v<T>) {
        if (isVirtualMember(identifier)) return nullptr; // holds a vtable offset: hook it with vtableSlot()
    }
    return toFuncPtr(identifier);
}

template <ResolvableIdentifier T>
[[nodiscard]] FuncPtr resolveIdentifier(T const& identifier) {
    return identifier.resolve();
}

[[nodiscard]] inline FuncPtr resolveIdentifier(Address address) noexcept { return reinterpret_cast<FuncPtr>(address); }
[[nodiscard]] inline FuncPtr resolveIdentifier(FuncPtr address) noexcept { return address; }

/// Installs the hooks on construction and removes them on destruction. Hooks are reference counted, so
/// several registrars (or copies of one) can share a hook.
template <class... Ts>
class HookRegistrar {
public:
    static void hook() { ((++Ts::autoHookCount == 1 ? Ts::hook() : 0), ...); }
    static void unhook() { ((--Ts::autoHookCount == 0 ? Ts::unhook() : false), ...); }

    HookRegistrar() noexcept { hook(); }
    ~HookRegistrar() noexcept { unhook(); }
    HookRegistrar(HookRegistrar const&) noexcept { ((++Ts::autoHookCount), ...); }
    HookRegistrar& operator=(HookRegistrar const& other) noexcept {
        if (this != std::addressof(other)) ((++Ts::autoHookCount), ...);
        return *this;
    }
    HookRegistrar(HookRegistrar&&) noexcept            = default;
    HookRegistrar& operator=(HookRegistrar&&) noexcept = default;
};

} // namespace minsa::memory

#define MINSA_HOOK_IMPL(REGISTER, FUNC_PTR, STATIC, CALL, DEF_TYPE, TYPE, PRIORITY, IDENTIFIER, RET_TYPE, ...)         \
    struct DEF_TYPE : public TYPE {                                                                                    \
        inline static ::std::atomic_uint autoHookCount{};                                                              \
                                                                                                                       \
        using FuncPtr      = ::minsa::memory::FuncPtr;                                                                 \
        using HookPriority = ::minsa::memory::HookPriority;                                                            \
        using OriginFuncType =                                                                                         \
            ::minsa::memory::AddConstIfOriginIs<RET_TYPE FUNC_PTR(__VA_ARGS__), decltype(IDENTIFIER)>;                 \
                                                                                                                       \
        inline static FuncPtr        hookTarget{};                                                                     \
        inline static OriginFuncType originFunc{};                                                                     \
        static_assert(sizeof(OriginFuncType) >= sizeof(::minsa::memory::Address));                                     \
                                                                                                                       \
        template <class... Args>                                                                                       \
        STATIC RET_TYPE origin(Args&&... params) {                                                                     \
            return CALL(::std::forward<Args>(params)...);                                                              \
        }                                                                                                              \
                                                                                                                       \
        STATIC RET_TYPE detour(__VA_ARGS__);                                                                           \
                                                                                                                       \
        /* 0 on success, -1 when the target could not be resolved or hooked. */                                        \
        static int hook() {                                                                                            \
            if (!hookTarget) hookTarget = ::minsa::memory::resolveIdentifier(IDENTIFIER);                              \
            if (!hookTarget) {                                                                                         \
                ::minsa::memory::detail::reportHookFailure(#DEF_TYPE, "target not found");                             \
                return -1;                                                                                             \
            }                                                                                                          \
            const int result = ::minsa::memory::hook(                                                                  \
                reinterpret_cast<::minsa::memory::Address>(hookTarget),                                                \
                reinterpret_cast<::minsa::memory::Address>(::minsa::memory::toFuncPtr(&DEF_TYPE::detour)),             \
                reinterpret_cast<::minsa::memory::Address*>(&originFunc),                                              \
                PRIORITY                                                                                               \
            );                                                                                                         \
            if (result != 0) ::minsa::memory::detail::reportHookFailure(#DEF_TYPE, "could not install the hook");      \
            return result;                                                                                             \
        }                                                                                                              \
                                                                                                                       \
        static bool unhook() {                                                                                         \
            if (!hookTarget) return false;                                                                             \
            return ::minsa::memory::unhook(                                                                            \
                reinterpret_cast<::minsa::memory::Address>(hookTarget),                                                \
                reinterpret_cast<::minsa::memory::Address>(::minsa::memory::toFuncPtr(&DEF_TYPE::detour))              \
            );                                                                                                         \
        }                                                                                                              \
    };                                                                                                                 \
    REGISTER;                                                                                                          \
    RET_TYPE DEF_TYPE::detour(__VA_ARGS__)

#define MINSA_AUTO_REG_HOOK_IMPL(FUNC_PTR, STATIC, CALL, DEF_TYPE, ...)                                                \
    MINSA_VA_EXPAND(MINSA_HOOK_IMPL(                                                                                   \
        inline ::minsa::memory::HookRegistrar<DEF_TYPE> DEF_TYPE##AutoRegister,                                        \
        FUNC_PTR,                                                                                                      \
        STATIC,                                                                                                        \
        CALL,                                                                                                          \
        DEF_TYPE,                                                                                                      \
        __VA_ARGS__                                                                                                    \
    ))

#define MINSA_MANUAL_REG_HOOK_IMPL(...) MINSA_VA_EXPAND(MINSA_HOOK_IMPL(, __VA_ARGS__))

#define MINSA_STATIC_HOOK_IMPL(...) MINSA_VA_EXPAND(MINSA_MANUAL_REG_HOOK_IMPL((*), static, originFunc, __VA_ARGS__))
#define MINSA_AUTO_STATIC_HOOK_IMPL(...) MINSA_VA_EXPAND(MINSA_AUTO_REG_HOOK_IMPL((*), static, originFunc, __VA_ARGS__))

#define MINSA_INSTANCE_HOOK_IMPL(DEF_TYPE, TYPE, ...)                                                                  \
    MINSA_VA_EXPAND(MINSA_MANUAL_REG_HOOK_IMPL((TYPE::*), , (this->*originFunc), DEF_TYPE, TYPE, __VA_ARGS__))
#define MINSA_AUTO_INSTANCE_HOOK_IMPL(DEF_TYPE, TYPE, ...)                                                             \
    MINSA_VA_EXPAND(MINSA_AUTO_REG_HOOK_IMPL((TYPE::*), , (this->*originFunc), DEF_TYPE, TYPE, __VA_ARGS__))

/// Hook for a static function of class TYPE. Install with DEF_TYPE::hook(), remove with DEF_TYPE::unhook().
#define MINSA_TYPE_STATIC_HOOK(DEF_TYPE, PRIORITY, TYPE, IDENTIFIER, RET_TYPE, ...)                                    \
    MINSA_VA_EXPAND(MINSA_STATIC_HOOK_IMPL(DEF_TYPE, TYPE, PRIORITY, IDENTIFIER, RET_TYPE, __VA_ARGS__))

/// Hook for a free function.
#define MINSA_STATIC_HOOK(DEF_TYPE, PRIORITY, IDENTIFIER, RET_TYPE, ...)                                               \
    MINSA_VA_EXPAND(                                                                                                   \
        MINSA_STATIC_HOOK_IMPL(DEF_TYPE, ::minsa::memory::Hook, PRIORITY, IDENTIFIER, RET_TYPE, __VA_ARGS__)           \
    )

/// Like MINSA_TYPE_STATIC_HOOK, installed and removed automatically.
#define MINSA_AUTO_TYPE_STATIC_HOOK(DEF_TYPE, PRIORITY, TYPE, IDENTIFIER, RET_TYPE, ...)                               \
    MINSA_VA_EXPAND(MINSA_AUTO_STATIC_HOOK_IMPL(DEF_TYPE, TYPE, PRIORITY, IDENTIFIER, RET_TYPE, __VA_ARGS__))

/// Like MINSA_STATIC_HOOK, installed and removed automatically.
#define MINSA_AUTO_STATIC_HOOK(DEF_TYPE, PRIORITY, IDENTIFIER, RET_TYPE, ...)                                          \
    MINSA_VA_EXPAND(                                                                                                   \
        MINSA_AUTO_STATIC_HOOK_IMPL(DEF_TYPE, ::minsa::memory::Hook, PRIORITY, IDENTIFIER, RET_TYPE, __VA_ARGS__)      \
    )

/// Hook for a member function of class TYPE; `this` inside the detour is the hooked object.
#define MINSA_TYPE_INSTANCE_HOOK(DEF_TYPE, PRIORITY, TYPE, IDENTIFIER, RET_TYPE, ...)                                  \
    MINSA_VA_EXPAND(MINSA_INSTANCE_HOOK_IMPL(DEF_TYPE, TYPE, PRIORITY, IDENTIFIER, RET_TYPE, __VA_ARGS__))

/// Hook for a member function whose class is not declared (`this` is an opaque object).
#define MINSA_INSTANCE_HOOK(DEF_TYPE, PRIORITY, IDENTIFIER, RET_TYPE, ...)                                             \
    MINSA_VA_EXPAND(                                                                                                   \
        MINSA_INSTANCE_HOOK_IMPL(DEF_TYPE, ::minsa::memory::Hook, PRIORITY, IDENTIFIER, RET_TYPE, __VA_ARGS__)         \
    )

#define MINSA_AUTO_TYPE_INSTANCE_HOOK(DEF_TYPE, PRIORITY, TYPE, IDENTIFIER, RET_TYPE, ...)                             \
    MINSA_VA_EXPAND(MINSA_AUTO_INSTANCE_HOOK_IMPL(DEF_TYPE, TYPE, PRIORITY, IDENTIFIER, RET_TYPE, __VA_ARGS__))

#define MINSA_AUTO_INSTANCE_HOOK(DEF_TYPE, PRIORITY, IDENTIFIER, RET_TYPE, ...)                                        \
    MINSA_VA_EXPAND(                                                                                                   \
        MINSA_AUTO_INSTANCE_HOOK_IMPL(DEF_TYPE, ::minsa::memory::Hook, PRIORITY, IDENTIFIER, RET_TYPE, __VA_ARGS__)    \
    )

#ifndef MINSA_NO_LL_MACROS
#define LL_TYPE_STATIC_HOOK(...)        MINSA_TYPE_STATIC_HOOK(__VA_ARGS__)
#define LL_STATIC_HOOK(...)             MINSA_STATIC_HOOK(__VA_ARGS__)
#define LL_AUTO_TYPE_STATIC_HOOK(...)   MINSA_AUTO_TYPE_STATIC_HOOK(__VA_ARGS__)
#define LL_AUTO_STATIC_HOOK(...)        MINSA_AUTO_STATIC_HOOK(__VA_ARGS__)
#define LL_TYPE_INSTANCE_HOOK(...)      MINSA_TYPE_INSTANCE_HOOK(__VA_ARGS__)
#define LL_INSTANCE_HOOK(...)           MINSA_INSTANCE_HOOK(__VA_ARGS__)
#define LL_AUTO_TYPE_INSTANCE_HOOK(...) MINSA_AUTO_TYPE_INSTANCE_HOOK(__VA_ARGS__)
#define LL_AUTO_INSTANCE_HOOK(...)      MINSA_AUTO_INSTANCE_HOOK(__VA_ARGS__)
#endif
