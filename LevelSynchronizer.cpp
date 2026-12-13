#include <Geode/Geode.hpp>
#include "ObjectString.hpp"
#include "TriggerRegistry.hpp"
using namespace geode::prelude;

namespace bs {
struct Block { Ref<GameObject> object; ObjectString data; };

// Level data is the only source of truth: call on open, not every frame.
std::vector<Block> readTriggers(LevelEditorLayer* editor) {
    std::vector<Block> out;
    for (auto obj : CCArrayExt<GameObject*>(editor->getAllObjects())) {
        if (!triggers().contains(obj->m_objectID)) continue;
        std::string raw = obj->getSaveString(editor);
        if (auto data = ObjectString::parse(raw)) out.push_back({obj, *data});
    }
    return out;
}

// Recreates the trigger from its full string, so unknown properties survive.
// Limitations: undo takes two steps; linked-object grouping needs in-game testing.
bool setProperty(LevelEditorLayer* editor, Block& block, std::string const& key, std::string const& value) {
    if (key == "1") return false;
    auto data = block.data;
    if (!data.set(key, value)) return false;
    auto made = editor->createObjectsFromString(data.str() + ";", false, false);
    if (!made || made->count() != 1) return false;
    if (editor->m_editorUI) editor->m_editorUI->deselectAll();
    editor->removeObject(block.object, false);
    block = {static_cast<GameObject*>(made->objectAtIndex(0)), data};
    return true;
}
}
