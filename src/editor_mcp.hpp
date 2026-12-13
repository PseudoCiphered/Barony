#pragma once

namespace EditorMCP
{
    // Starts the local MCP bridge. The transport thread only handles IPC;
    // all editor state access is dispatched by processPending() on the main thread.
    bool init();
    void processPending();
    void shutdown();
}
