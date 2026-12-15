#pragma once

// Umbrella header: pulls in the whole public API.

#include "minsa/api/Global.h"

#include "minsa/api/data/Version.h"
#include "minsa/api/event/EventBus.h"
#include "minsa/api/io/Logger.h"
#include "minsa/api/memory/Hook.h"
#include "minsa/api/memory/Memory.h"
#include "minsa/api/memory/Patch.h"
#include "minsa/api/memory/Signature.h"
#include "minsa/api/memory/Symbol.h"
#include "minsa/api/memory/VTable.h"
#include "minsa/api/thread/InterruptableSleep.h"
#include "minsa/api/thread/ThreadName.h"
#include "minsa/api/thread/ThreadPoolExecutor.h"
#include "minsa/api/utils/Base64Utils.h"
#include "minsa/api/utils/HashUtils.h"
#include "minsa/api/utils/StringUtils.h"
#include "minsa/api/ui/Runtime.h"
#include "minsa/api/ui/JsonUIButtonRegistry.hpp"
#include "minsa/api/modmenu/ModMenu.hpp"
#include "minsa/api/modmenu/Bridge.h"
#if defined(MINSA_HAS_FMOD)
#include "minsa/api/ui/fmod_sound_player.hpp"
#endif

namespace minsa {

enum class Architecture : uint8 {
    Unknown,
    ARM32,
    AArch64,
    X86,
    X86_64,
};

/// Architecture libminsa.so was built for.
MINSA_NDAPI Architecture architecture() noexcept;

/// Version of the loaded libminsa.so, e.g. "2.0.0".
MINSA_NDAPI data::Version version() noexcept;

} // namespace minsa
