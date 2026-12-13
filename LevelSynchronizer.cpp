#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>
#include <functional>
#include <map>
#include <unordered_set>
#include "Metadata.hpp"
#include "TriggerRegistry.hpp"
using namespace geode::prelude;

namespace bs {
constexpr int SPAWN = 1268;
static int num(std::string const& s) { return utils::numFromString<int>(s).unwrapOr(0); }

static CCLabelBMFont* text(std::string const& str, float height, float width) {
    auto l = CCLabelBMFont::create(str.c_str(), "cyr.fnt"_spr);
    auto size = l->getContentSize();
    if (size.width > 0.f && size.height > 0.f) l->setScale(std::min(height / size.height, width / size.width));
    return l;
}

// Names live in mod save data only; the level itself is not touched.
class NameTags : public CCNode {
    LevelEditorLayer* m_editor = nullptr;
    std::string m_key;
    std::vector<Record> m_lost;
public:
    std::map<GameObject*, std::pair<Ref<GameObject>, std::string>> names;
    static NameTags* get(LevelEditorLayer* e) {
        if (auto n = e->m_objectLayer->getChildByID("bs-names")) return static_cast<NameTags*>(n);
        auto t = new NameTags(); t->init(); t->autorelease();
        t->m_editor = e;
        t->m_key = "names:" + std::string(e->m_level->m_levelName);
        t->setID("bs-names");
        e->m_objectLayer->addChild(t, 10000);
        t->load();
        t->tick(0.f);
        t->schedule(schedule_selector(NameTags::tick), .5f);
        return t;
    }
    Record record(GameObject* o) {
        std::string raw = o->getSaveString(m_editor), print;
        if (auto data = ObjectString::parse(raw)) print = fingerprint(*data);
        return {o->m_objectID, o->getPositionX(), o->getPositionY(), print, ""};
    }
    // Lines: "id,x,y<TAB>fingerprint<TAB>name"; the 0.1 format "id,x,y,name" is still read.
    void load() {
        auto all = Mod::get()->getSavedValue<std::string>(m_key);
        std::vector<Record> saved, live;
        std::vector<GameObject*> objects;
        for (size_t a = 0, b; (b = all.find('\n', a)) != std::string::npos; a = b + 1) {
            auto line = all.substr(a, b - a);
            size_t c1 = line.find(','), c2 = line.find(',', c1 + 1), tab = line.find('\t');
            size_t end = tab != std::string::npos ? tab : line.find(',', c2 + 1);
            if (c2 == std::string::npos || end == std::string::npos) continue;
            Record r{num(line.substr(0, c1)),
                utils::numFromString<float>(line.substr(c1 + 1, c2 - c1 - 1)).unwrapOr(0.f),
                utils::numFromString<float>(line.substr(c2 + 1, end - c2 - 1)).unwrapOr(0.f), "", ""};
            if (tab != std::string::npos) {
                auto second = line.find('\t', tab + 1);
                if (second == std::string::npos) continue;
                r.print = line.substr(tab + 1, second - tab - 1);
                r.name = line.substr(second + 1);
            } else r.name = line.substr(end + 1);
            saved.push_back(r);
        }
        for (auto obj : CCArrayExt<GameObject*>(m_editor->getAllObjects()))
            if (triggers().contains(obj->m_objectID)) { live.push_back(record(obj)); objects.push_back(obj); }
        auto found = match(saved, live);
        for (size_t i = 0; i < saved.size(); ++i) {
            if (found[i] >= 0) names[objects[found[i]]] = {objects[found[i]], saved[i].name};
            else m_lost.push_back(saved[i]); // kept, not deleted
        }
    }
    static std::string line(Record const& r, std::string const& name) {
        return fmt::format("{},{},{}\t{}\t{}\n", r.id, r.x, r.y, r.print, name);
    }
    void tick(float) {
        this->removeAllChildren();
        std::unordered_set<GameObject*> alive;
        for (auto o : CCArrayExt<GameObject*>(m_editor->getAllObjects())) alive.insert(o);
        std::string out;
        for (auto& r : m_lost) out += line(r, r.name);
        bool show = Mod::get()->getSettingValue<bool>("show-names");
        for (auto& [ptr, entry] : names) {
            if (!alive.contains(ptr)) continue;
            out += line(record(ptr), entry.second);
            if (!show) continue;
            auto l = text(entry.second, 9.f, 120.f);
            l->setPosition(ptr->getPosition() + ccp(0.f, 24.f));
            this->addChild(l);
        }
        Mod::get()->setSavedValue<std::string>(m_key, out);
    }
    std::string nameOf(GameObject* o) { return names.contains(o) ? names[o].second : ""; }
    void rename(GameObject* o, std::string const& n) {
        if (n.empty()) names.erase(o); else names[o] = {o, n};
        tick(0.f);
    }
};

struct Block { Ref<GameObject> object; ObjectString data; CCPoint pos; };

static bool inGroup(ObjectString const& d, std::string const& g) {
    return ("." + d.get("57") + ".").find("." + g + ".") != std::string::npos;
}
static bool isChild(Block const& parent, Block const& child) {
    auto g = parent.data.get("51");
    return parent.object->m_objectID == SPAWN && num(g) > 0 && &parent != &child
        && child.data.get("62") == "1" && inGroup(child.data, g);
}

// Recreates the trigger from its full string, so unknown properties survive.
static bool replace(LevelEditorLayer* e, Block& b, ObjectString const& data) {
    auto made = e->createObjectsFromString(data.str() + ";", false, false);
    if (!made || made->count() != 1) return false;
    auto tags = NameTags::get(e);
    auto name = tags->nameOf(b.object);
    tags->names.erase(b.object);
    if (e->m_editorUI) e->m_editorUI->deselectAll();
    e->removeObject(b.object, false);
    b.object = static_cast<GameObject*>(made->objectAtIndex(0));
    b.data = data;
    tags->rename(b.object, name);
    return true;
}

static ObjectString leaveGroup(ObjectString const& d, std::string const& g) {
    std::string groups = "." + d.get("57") + ".";
    if (auto at = groups.find("." + g + "."); at != std::string::npos) groups.erase(at, g.size() + 1);
    groups = groups.size() > 2 ? groups.substr(1, groups.size() - 2) : "";
    std::string out;
    for (auto& [k, v] : d.props()) {
        if (k == "62" || (k == "57" && groups.empty())) continue;
        if (!out.empty()) out += ',';
        out += k + ',' + (k == "57" ? groups : v);
    }
    return *ObjectString::parse(out);
}

struct Category { char const* name; ccColor3B color; std::vector<int> ids; };
static std::vector<Category> const& categories() {
    static std::vector<Category> const list{
        {"Events", {215, 180, 20}, {1595, 1815, 3609}},
        {"Motion", {50, 110, 220}, {901, 1346, 2067, 1347}},
        {"Looks", {140, 70, 200}, {1007, 899, 1006}},
        {"Control", {190, 135, 30}, {1268, 1616, 1049, 3607, 1912, 2068}},
        {"Logic", {40, 145, 70}, {1611, 1811, 3620}},
        {"Data", {225, 115, 30}, {3619, 1817, 3614}},
        {"Camera", {20, 145, 160}, {1913, 1914, 1916, 2015}},
        {"Sound", {210, 70, 140}, {1934, 3602, 3603, 3605}},
        {"Effects", {200, 55, 55}, {1520}},
        {"Gameplay", {70, 165, 220}, {2066}}};
    return list;
}
static ccColor3B colorOf(int id) {
    for (auto& c : categories())
        if (std::find(c.ids.begin(), c.ids.end(), id) != c.ids.end()) return c.color;
    return {100, 100, 100};
}

class NamePopup : public Popup {
    Function<void(std::string)> m_done;
    bool init(std::string const& old, Function<void(std::string)> done) {
        if (!Popup::init(260.f, 130.f)) return false;
        this->setTitle("Trigger name");
        auto input = TextInput::create(210.f, "Name", "cyr.fnt"_spr);
        input->setCommonFilter(CommonFilter::Any);
        input->setString(old);
        input->setPosition({130.f, 70.f});
        m_mainLayer->addChild(input);
        auto ok = CCMenuItemExt::createSpriteExtra(ButtonSprite::create("OK"),
            [this, input](auto) {
                m_done(std::string(input->getString().c_str()));
                this->onClose(nullptr);
            });
        ok->setPosition({70.f, 30.f});
        m_buttonMenu->addChild(ok);
        // Takes the clipboard as is, bypassing GD's text field (which may drop Cyrillic).
        auto paste = CCMenuItemExt::createSpriteExtra(ButtonSprite::create("Paste"), [this](auto) {
            auto copied = utils::clipboard::read();
            if (copied.empty()) {
                Notification::create("Clipboard is empty", NotificationIcon::Warning)->show();
                return;
            }
            m_done(std::string(copied.c_str()));
            this->onClose(nullptr);
        });
        paste->setPosition({175.f, 30.f});
        m_buttonMenu->addChild(paste);
        m_done = std::move(done);
        return true;
    }
public:
    static void open(std::string const& old, Function<void(std::string)> done) {
        auto p = new NamePopup();
        if (p->init(old, std::move(done))) { p->autorelease(); p->show(); }
        else delete p;
    }
};

class Workspace : public Popup {
    LevelEditorLayer* m_editor = nullptr;
    std::vector<Block> m_blocks;
    std::map<GameObject*, CCPoint> m_places;
    CCNode* m_content = nullptr;
    CCNode* m_decor = nullptr;
    float m_w = 0.f, m_h = 0.f;
    int m_category = -1, m_selected = -1, m_drag = -1;
    CCPoint m_start, m_last;

    void button(std::string const& text, float x, float y, Function<void()> action) {
        auto spr = ButtonSprite::create(text.c_str());
        spr->setScale(.45f);
        auto item = CCMenuItemExt::createSpriteExtra(spr, [action = std::move(action)](auto) mutable { action(); });
        item->setPosition({x, y});
        m_buttonMenu->addChild(item);
    }
    // Never destroy a button from inside its own callback.
    void later(Function<void()> change) {
        queueInMainThread([self = Ref(this), change = std::move(change)]() mutable {
            change();
            self->refresh();
        });
    }
    void renameSelected() {
        auto tags = NameTags::get(m_editor);
        Ref<GameObject> obj = m_blocks[m_selected].object;
        NamePopup::open(tags->nameOf(obj), [self = Ref(this), tags, obj](std::string n) {
            std::replace(n.begin(), n.end(), '\t', ' ');
            std::replace(n.begin(), n.end(), '\n', ' ');
            tags->rename(obj, n);
            self->refresh();
        });
    }
    void warn(char const* text) { Notification::create(text, NotificationIcon::Warning)->show(); }

    void reload() {
        m_blocks.clear();
        for (auto obj : CCArrayExt<GameObject*>(m_editor->getAllObjects())) {
            if (!triggers().contains(obj->m_objectID)) continue;
            std::string raw = obj->getSaveString(m_editor);
            if (auto data = ObjectString::parse(raw)) m_blocks.push_back({obj, *data, {}});
        }
    }
    void layout() {
        std::unordered_set<int> done;
        std::function<void(int, CCPoint, float&)> place = [&](int i, CCPoint at, float& y) {
            done.insert(i);
            m_blocks[i].pos = at;
            y = at.y - 30.f;
            for (int j = 0; j < (int)m_blocks.size(); ++j)
                if (!done.contains(j) && isChild(m_blocks[i], m_blocks[j]))
                    place(j, {at.x + (m_blocks[j].object->m_objectID == SPAWN ? 10.f : 0.f), y}, y);
        };
        int column = 0;
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < (int)m_blocks.size(); ++i) {
                bool child = std::any_of(m_blocks.begin(), m_blocks.end(),
                    [&](Block const& p) { return isChild(p, m_blocks[i]); });
                if (done.contains(i) || (child && pass == 0)) continue;
                auto key = m_blocks[i].object.data();
                auto at = m_places.contains(key) ? m_places[key]
                    : ccp(105.f + (column % 2) * 150.f, m_h - 60.f - (column / 2) * 100.f);
                ++column;
                float y = 0.f;
                place(i, at, y);
            }
    }
    CCNode* draw(Block const& b, bool selected) {
        auto node = CCNode::create();
        auto color = colorOf(b.object->m_objectID);
        auto rect = [&](ccColor3B c, float x, float y, float w, float h) {
            auto l = CCLayerColor::create({c.r, c.g, c.b, 255}, w, h);
            l->setPosition({x, y});
            node->addChild(l);
        };
        if (selected) rect({255, 255, 255}, -2.f, -2.f, 134.f, 32.f);
        rect(color, 0.f, 0.f, 130.f, 28.f);
        rect({30, 30, 40}, 12.f, 24.f, 22.f, 4.f);  // notch
        rect(color, 12.f, -4.f, 22.f, 4.f);         // tab
        auto name = NameTags::get(m_editor)->nameOf(b.object);
        std::string title = triggers().at(b.object->m_objectID);
        if (!name.empty()) title += ": " + name;
        auto info = "T " + b.data.get("51") + "   G " + b.data.get("57") + "   time " + b.data.get("10");
        for (auto [str, y, h] : {std::tuple{title, 18.f, 10.f}, std::tuple{info, 7.f, 7.f}}) {
            auto l = text(str, h, 122.f);
            l->setAnchorPoint({0.f, .5f});
            l->setPosition({5.f, y});
            node->addChild(l);
        }
        node->setPosition(b.pos);
        return node;
    }
    void add(int id) {
        auto win = CCDirector::get()->getWinSize();
        auto at = m_editor->m_objectLayer->convertToNodeSpace({win.width / 2.f, win.height / 2.f + 40.f});
        at.x += (m_blocks.size() % 8) * 30.f;
        if (!m_editor->createObject(id, at, false)) warn("Could not create the trigger");
        reload();
    }
    void step(char const* key, float delta) {
        auto& b = m_blocks[m_selected];
        auto data = b.data;
        float v = utils::numFromString<float>(data.get(key)).unwrapOr(0.f);
        data.set(key, fmt::format("{}", std::clamp(v + delta, 0.f, 9999.f)));
        replace(m_editor, b, data);
    }
    void refresh() {
        layout();
        m_content->removeAllChildren();
        m_buttonMenu->removeAllChildren();
        for (int i = 0; i < (int)m_blocks.size(); ++i)
            m_content->addChild(draw(m_blocks[i], i == m_selected));
        m_decor->removeAllChildren();
        auto stripe = [this](ccColor3B c, float y) {
            auto l = CCLayerColor::create({c.r, c.g, c.b, 255}, 7.f, 18.f);
            l->setPosition({5.f, y - 9.f});
            m_decor->addChild(l);
        };
        auto const& list = categories();
        if (m_category < 0) {
            for (int n = 0; n < (int)list.size(); ++n) {
                float y = m_h - 45.f - n * 22.f;
                stripe(list[n].color, y);
                button(list[n].name, 52.f, y, [this, n] { later([this, n] { m_category = n; }); });
            }
        } else {
            auto const& category = list[m_category];
            button("< Back", 52.f, m_h - 45.f, [this] { later([this] { m_category = -1; }); });
            for (int n = 0; n < (int)category.ids.size(); ++n) {
                int id = category.ids[n];
                float y = m_h - 75.f - n * 28.f;
                stripe(category.color, y);
                button(std::string("+") + triggers().at(id), 52.f, y,
                    [this, id] { later([this, id] { add(id); }); });
            }
        }
        if (m_selected < 0) return;
        auto act = [this](char const* text, float x, char const* key, float delta) {
            button(text, x, 22.f, [this, key, delta] { later([this, key, delta] { step(key, delta); }); });
        };
        button("Name", 125.f, 22.f, [this] { renameSelected(); });
        act("T-", 175.f, "51", -1.f);
        act("T+", 210.f, "51", 1.f);
        act("time-", 255.f, "10", -.25f);
        act("time+", 305.f, "10", .25f);
        button("Delete", 360.f, 22.f, [this] { later([this] {
            auto obj = m_blocks[m_selected].object;
            NameTags::get(m_editor)->names.erase(obj);
            if (m_editor->m_editorUI) m_editor->m_editorUI->deselectAll();
            m_editor->removeObject(obj, false);
            m_selected = -1;
            reload();
        }); });
    }
    void drop(int i) {
        auto& b = m_blocks[i];
        int parent = -1, target = -1;
        for (int j = 0; j < (int)m_blocks.size(); ++j) {
            if (isChild(m_blocks[j], b)) parent = j;
            if (j != i && std::abs(m_blocks[j].pos.x - b.pos.x) < 40.f
                && std::abs(m_blocks[j].pos.y - 30.f - b.pos.y) < 18.f) target = j;
        }
        int head = -1;
        if (target >= 0) {
            if (m_blocks[target].object->m_objectID == SPAWN) head = target;
            else for (int j = 0; j < (int)m_blocks.size(); ++j)
                if (isChild(m_blocks[j], m_blocks[target])) head = j;
            if (head < 0) warn("A chain must start with a Spawn block");
        }
        if (head == i || (head >= 0 && isChild(b, m_blocks[head]))) {
            warn("Loops are not created by dragging");
            return;
        }
        if (head == parent && head >= 0) return;
        auto data = b.data;
        if (parent >= 0) data = leaveGroup(data, m_blocks[parent].data.get("51"));
        if (head >= 0) {
            auto& h = m_blocks[head];
            if (num(h.data.get("51")) <= 0) {
                auto hd = h.data;
                hd.set("51", std::to_string(m_editor->getNextFreeGroupID({})));
                if (!replace(m_editor, h, hd)) return;
            }
            auto g = h.data.get("51");
            auto groups = data.get("57");
            if (!inGroup(data, g)) data.set("57", groups.empty() ? g : groups + "." + g);
            data.set("62", "1");
        }
        if (parent >= 0 || head >= 0) replace(m_editor, b, data);
    }
    bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
        m_start = m_last = m_mainLayer->convertToNodeSpace(touch->getLocation());
        m_drag = -1;
        auto p = m_start - m_content->getPosition();
        for (int i = 0; i < (int)m_blocks.size(); ++i)
            if (CCRect(m_blocks[i].pos.x, m_blocks[i].pos.y, 130.f, 28.f).containsPoint(p)) m_drag = i;
        return true;
    }
    void ccTouchMoved(CCTouch* touch, CCEvent*) override {
        auto p = m_mainLayer->convertToNodeSpace(touch->getLocation());
        auto delta = p - m_last;
        m_last = p;
        if (m_drag < 0) { m_content->setPosition(m_content->getPosition() + delta); return; }
        m_blocks[m_drag].pos = m_blocks[m_drag].pos + delta;
        static_cast<CCNode*>(m_content->getChildren()->objectAtIndex(m_drag))->setPosition(m_blocks[m_drag].pos);
    }
    void ccTouchEnded(CCTouch*, CCEvent*) override {
        if (ccpDistance(m_start, m_last) < 6.f) {
            bool again = m_drag >= 0 && m_selected == m_drag; // second tap renames
            m_selected = m_drag;
            if (again) { m_drag = -1; refresh(); renameSelected(); return; }
        }
        else if (m_drag >= 0) {
            auto key = m_blocks[m_drag].object.data();
            auto pos = m_blocks[m_drag].pos;
            m_selected = m_drag;
            drop(m_drag);
            m_places.erase(key);
            m_places[m_blocks[m_drag].object.data()] = pos;
        }
        m_drag = -1;
        refresh();
    }
    void ccTouchCancelled(CCTouch*, CCEvent*) override { m_drag = -1; refresh(); }

    bool init(LevelEditorLayer* editor) {
        auto win = CCDirector::get()->getWinSize();
        m_w = win.width - 40.f;
        m_h = 290.f;
        if (!Popup::init(m_w, m_h)) return false;
        m_editor = editor;
        this->setTitle("BlockScript");
        auto stencil = CCLayerColor::create({255, 255, 255, 255}, m_w - 105.f, m_h - 75.f);
        stencil->setPosition({98.f, 40.f});
        auto clip = CCClippingNode::create(stencil);
        m_content = CCNode::create();
        m_decor = CCNode::create();
        m_mainLayer->addChild(m_decor);
        clip->addChild(m_content);
        m_mainLayer->addChild(clip);
        reload();
        refresh();
        return true;
    }
public:
    static void open(LevelEditorLayer* e) {
        auto p = new Workspace();
        if (p->init(e)) { p->autorelease(); p->show(); }
        else delete p;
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
        auto item = CCMenuItemExt::createSpriteExtra(spr, [editor](auto) { bs::Workspace::open(editor); });
        item->setPosition({185.f, CCDirector::get()->getWinSize().height - 18.f});
        menu->addChild(item);
        this->addChild(menu, 10);
        queueInMainThread([ref = Ref(editor)] { if (ref->m_objectLayer) bs::NameTags::get(ref); });
        return true;
    }
};
