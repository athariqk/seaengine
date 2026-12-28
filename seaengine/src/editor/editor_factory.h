#pragma once

#include <ncore/memory.h>

namespace nc {
class Scene;
} // namespace nc

namespace sea::editor {

class Editor;

/**
 * @brief Assembles editor windows.
 */
nc::Ptr<Editor> create_editor( nc::Scene& p_scene );

} // namespace sea::editor
