#pragma once

#include <string>
#include <vector>

namespace animated_mojang {

struct Config {
    bool enabled = true;
    bool minecraftTitleAnimation = true;
    bool caveBackground = true;
    bool replayOnReturnToMenu = false;
    bool blockMenuInputDuringIntro = true;
    double maxPresentationSeconds = 15.0;
    // Cave renderer: "vulkan" (default; falls back to OpenGL ES automatically when the device or driver
    // cannot do it) or "opengles" (never try Vulkan).
    std::string renderer = "vulkan";
    bool preferVulkan() const { return renderer != "opengles" && renderer != "gles" && renderer != "opengl"; }
    std::vector<std::string> menuScreenNames = {
        "start_screen",
        "/main-menu",
        "main_menu_screen"
    };
};

}
