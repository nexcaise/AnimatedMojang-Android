#pragma once

#include "minsa/api/Global.h"

#include <cstddef>
#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MinsaModMenuConfigV1 {
    const char* key;
    const char* display_name;
    int32_t type;
    const char* default_value;
    const char* min_value;
    const char* max_value;
    const char* depends_on;
    const char* const* choices;
    size_t choice_count;
} MinsaModMenuConfigV1;

typedef void (*MinsaModMenuToggleCallbackV1)(void* user_data, const char* module_id, int enabled);
typedef void (*MinsaModMenuConfigCallbackV1)(void* user_data, const char* module_id,
                                             const char* key, const char* value);
typedef void (*MinsaModMenuKeybindCallbackV1)(void* user_data, const char* module_id,
                                              const char* key, int is_down);
typedef void (*MinsaModMenuDestroyCallbackV1)(void* user_data);

typedef struct MinsaModMenuModuleV1 {
    uint32_t struct_size;
    const char* module_id;
    const char* display_name;
    const char* description;
    const char* mod_id;
    int default_enabled;
    int hide_in_hud_editor;
    const MinsaModMenuConfigV1* configs;
    size_t config_count;
    void* user_data;
    MinsaModMenuToggleCallbackV1 on_toggle;
    MinsaModMenuConfigCallbackV1 on_config_changed;
    MinsaModMenuKeybindCallbackV1 on_keybind;
    MinsaModMenuDestroyCallbackV1 destroy_user_data;
} MinsaModMenuModuleV1;

/// C ABI bridge used by Preloader. After struct_size is validated, ownership of
/// user_data transfers to Minsa; destroy_user_data runs exactly once, including
/// when later validation or registry insertion fails.
MINSA_API int minsa_modmenu_register_module_v1(const MinsaModMenuModuleV1* module);
MINSA_API void minsa_modmenu_unregister_module_v1(const char* module_id);
MINSA_API void minsa_modmenu_unregister_mod_v1(const char* mod_id);
MINSA_API void minsa_modmenu_set_module_enabled_v1(const char* module_id, int enabled);
MINSA_API int minsa_modmenu_set_config_v1(const char* module_id, const char* key, const char* value);
MINSA_API void minsa_modmenu_open_v1(void);
MINSA_API void minsa_modmenu_close_v1(void);

#ifdef __cplusplus
}
#endif
