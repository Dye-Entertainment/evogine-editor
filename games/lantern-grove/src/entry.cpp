#include "core/entry.h"
#include "game.h"

int core::entry()
{
    Game application;
    WindowInfo window_info;
    window_info.windowName = "Lantern Grove";
    window_info.windowSize = IVec2{768, 672};
    const Bool initialized = application.Initialize(window_info);
    if (initialized)
    {
        application.Update();
    }
    application.Destroy();
    return initialized ? 0 : 1;
}
