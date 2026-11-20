#include "core/entry.h"
#include "editor_application.h"

int core::entry()
{
    editor::EditorApplication application;
    core::WindowInfo window_info;
    window_info.windowName = "Evogine Editor";
    window_info.windowSize = {1600, 900};
    if (application.Initialize(window_info))
    {
        application.Update();
    }

    application.Destroy();
    return 0;
}
