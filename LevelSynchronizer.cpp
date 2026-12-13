#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/Popup.hpp>
#include <algorithm>
#include "ObjectString.hpp"
#include "TriggerRegistry.hpp"
using namespace geode::prelude;

namespace bs {
struct Block { Ref<GameObject> object; ObjectString data; };

std::vector<Block> readTriggers(LevelEditorLayer* editor) {
    std::vector<Block> out;
    for (auto obj : CCArrayExt<GameObject*>(editor->getAllObjects())) {
        if (!triggers().contains(obj->m_objectID)) continue;
        std::string raw = obj->getSaveString(editor);
        if (auto data = ObjectString::parse(raw)) out.push_back({obj, *data});
    }
    return out;
}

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

static ccColor4B colorOf(int id) {
    switch (id) {
        case 901: case 1346: case 2067: case 1347: return {50, 110, 220, 255}; // motion
        case 1007: case 899: case 1006: return {140, 70, 200, 255};            // looks
        case 1268: case 1616: case 1049: case 3607: return {200, 150, 30, 255};// control
        case 1913: case 1914: case 1916: case 2015: case 1520: return {20, 150, 160, 255};
        case 1934: case 3602: case 3603: case 3605: return {210, 70, 140, 255};
        default: return {40, 150, 70, 255};                                    // logic
    }
}

class ScriptPopup : public Popup {
    static constexpr int PER_PAGE = 5;
    LevelEditorLayer* m_editor = nullptr;
    std::vector<Block> m_blocks;
    CCNode* m_content = nullptr;
    int m_page = 0;

    void button(char const* text, float x, float y, Function<void()> action) {
        auto spr = ButtonSprite::create(text);
        spr->setScale(.5f);
        auto item = CCMenuItemExt::createSpriteExtra(spr, [action = std::move(action)](auto) mutable { action(); });
        item->setPosition({x, y});
        m_buttonMenu->addChild(item);
    }

    void label(std::string const& text, float x, float y, float scale) {
        auto l = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
        l->setAnchorPoint({0.f, .5f});
        l->setPosition({x, y});
        l->setScale(scale);
        m_content->addChild(l);
    }

    // Rebuild on the next frame: the pressed button must not be destroyed inside its callback.
    void later(Function<void()> change) {
        queueInMainThread([self = Ref(this), change = std::move(change)]() mutable {
            change();
            self->refresh();
        });
    }

    void changeTarget(size_t i, int delta) {
        int value = utils::numFromString<int>(m_blocks[i].data.get("51")).unwrapOr(0);
        value = std::clamp(value + delta, 0, 9999);
        later([this, i, value] {
            if (!setProperty(m_editor, m_blocks[i], "51", std::to_string(value)))
                Notification::create("Could not change the trigger", NotificationIcon::Error)->show();
        });
    }

    void refresh() {
        m_content->removeAllChildren();
        m_buttonMenu->removeAllChildren();
        int count = static_cast<int>(m_blocks.size());
        int pages = std::max(1, (count + PER_PAGE - 1) / PER_PAGE);
        m_page = std::clamp(m_page, 0, pages - 1);
        if (!count) label("No supported triggers in this level", 60.f, 125.f, .45f);

        for (int n = 0; n < PER_PAGE && m_page * PER_PAGE + n < count; ++n) {
            size_t i = m_page * PER_PAGE + n;
            auto& data = m_blocks[i].data;
            int id = m_blocks[i].object->m_objectID;
            float y = 188.f - n * 34.f;

            auto back = CCLayerColor::create(colorOf(id), 340.f, 30.f);
            back->setPosition({20.f, y - 15.f});
            m_content->addChild(back);

            label(triggers().at(id), 28.f, y + 6.f, .4f);
            auto groups = data.get("57");
            auto target = data.get("51");
            label("Target: " + (target.empty() ? std::string("-") : target)
                + "   Groups: " + (groups.empty() ? std::string("-") : groups), 28.f, y - 8.f, .25f);

            button("-", 300.f, y, [this, i] { changeTarget(i, -1); });
            button("+", 338.f, y, [this, i] { changeTarget(i, 1); });
        }
        label(fmt::format("Page {}/{}", m_page + 1, pages), 150.f, 20.f, .4f);
        button("<", 100.f, 20.f, [this] { later([this] { --m_page; }); });
        button(">", 280.f, 20.f, [this] { later([this] { ++m_page; }); });
    }

    bool init(LevelEditorLayer* editor) {
        if (!Popup::init(380.f, 240.f)) return false;
        m_editor = editor;
        m_blocks = readTriggers(editor);
        this->setTitle("BlockScript");
        m_content = CCNode::create();
        m_mainLayer->addChild(m_content);
        refresh();
        return true;
    }

public:
    static ScriptPopup* create(LevelEditorLayer* editor) {
        auto ret = new ScriptPopup();
        if (ret->init(editor)) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }
};
}

class $modify(BlockScriptEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        auto spr = ButtonSprite::create("Script");
        spr->setScale(.6f);
        auto item = CCMenuItemExt::createSpriteExtra(spr, [editor](auto) {
            if (auto popup = bs::ScriptPopup::create(editor)) popup->show();
        });
        item->setPosition({45.f, CCDirector::get()->getWinSize().height / 2.f + 30.f});
        menu->addChild(item);
        this->addChild(menu, 10);
        return true;
    }
};
