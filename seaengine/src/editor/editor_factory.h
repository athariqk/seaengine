#pragma once

#include <ncore/foundation/memory.h>

namespace nc {
class RenderService;
class Scene;
} // namespace nc

namespace sea::editor {

class Editor;

/**
 * @brief Assembles editor windows.
 */
nc::Ptr<Editor> create_editor( nc::Scene& p_scene );

} // namespace sea::editor
