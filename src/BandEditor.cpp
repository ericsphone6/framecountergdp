#include "Shared.hpp"

#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/ui/ColorPickPopup.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/TextInput.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

// Band editor: a popup to edit the counter's rows one by one (color, label, range),
// reorder, add and remove them. It writes the "hud-bands" / "cbf-bands" text settings.

namespace fpc {

    struct BandRow {
        std::string label;
        std::string from;
        std::string to; // empty = just "from", "+" = from and up
        ccColor3B color{255, 255, 255};
    };

    static std::string formatNumber(double v) {
        if (std::fabs(v - std::round(v)) < 1e-9) return std::to_string(static_cast<long long>(std::llround(v)));
        auto s = fmt::format("{:.3f}", v);
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
        return s;
    }

    static std::vector<BandRow> rowsFrom(std::vector<Band> const& bands) {
        std::vector<BandRow> rows;
        for (auto const& b : bands) {
            BandRow r;
            r.from = formatNumber(b.lo);
            if (b.hi >= 1e8) r.to = "+";
            else if (b.hi != b.lo) r.to = formatNumber(b.hi);
            std::string range = r.to.empty() ? r.from : (r.to == "+" ? r.from + "+" : r.from + "-" + r.to);
            r.label = b.label == range ? std::string() : b.label;
            r.color = b.color;
            rows.push_back(r);
        }
        return rows;
    }

    static bool parseNumber(std::string const& s, bool integer, double& out) {
        if (s.empty()) return false;
        char* end = nullptr;
        out = std::strtod(s.c_str(), &end);
        if (end == s.c_str() || *end != '\0' || out < 0.0) return false;
        if (integer && std::fabs(out - std::round(out)) > 1e-9) return false;
        return true;
    }

    // rows -> settings text, or an error message
    static bool rowsToText(std::vector<BandRow> const& rows, bool cbf, std::string& text, std::string& error) {
        text.clear();
        if (rows.empty()) {
            error = "Add at least one band.";
            return false;
        }
        for (size_t i = 0; i < rows.size(); i++) {
            auto const& r = rows[i];
            double lo = 0.0, hi = 0.0;
            if (!parseNumber(r.from, !cbf, lo)) {
                error = fmt::format("Band {}: \"From\" must be a {} number.", i + 1, cbf ? "positive" : "whole");
                return false;
            }
            std::string range;
            if (r.to.empty()) {
                if (cbf) {
                    error = fmt::format("Band {}: CBF bands need a \"To\" (or + for and up).", i + 1);
                    return false;
                }
                range = r.from;
            } else if (r.to == "+") {
                range = r.from + "+";
            } else {
                if (!parseNumber(r.to, !cbf, hi) || hi < lo) {
                    error = fmt::format("Band {}: \"To\" must be a number at least \"From\", or +.", i + 1);
                    return false;
                }
                range = r.from + "-" + r.to;
            }
            std::string label;
            for (char c : r.label) {
                if (c != ',' && c != '#' && c != '=') label += c;
            }
            while (!label.empty() && label.back() == ' ') label.pop_back();
            while (!label.empty() && label.front() == ' ') label.erase(label.begin());

            if (!text.empty()) text += ", ";
            text += range;
            if (!label.empty() && label != range) text += "=" + label;
            text += fmt::format(" #{:02X}{:02X}{:02X}", r.color.r, r.color.g, r.color.b);
        }
        return true;
    }

    static char const* settingKey(bool cbf) {
        return cbf ? "cbf-bands" : "hud-bands";
    }

    // ============================================================ popup

    class BandEditorPopup : public geode::Popup {
    public:
        static BandEditorPopup* create(bool cbf) {
            auto* ret = new BandEditorPopup();
            if (ret->initEditor(cbf)) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

    protected:
        static constexpr float kW = 440.f;
        static constexpr float kH = 290.f;
        static constexpr float kListW = 410.f;
        static constexpr float kListH = 165.f;

        bool initEditor(bool cbf) {
            if (!Popup::init(kW, kH)) return false;
            this->setID("band-editor"_spr);
            m_cbf = cbf;
            m_rows[0] = rowsFrom(frameBands());
            m_rows[1] = rowsFrom(cbfBands());

            // tabs
            m_tabs = CCMenu::create();
            m_tabs->setContentSize({300.f, 26.f});
            m_tabs->setLayout(RowLayout::create()->setGap(6.f));
            m_mainLayer->addChildAtPosition(m_tabs, Anchor::Top, {0.f, -44.f});

            // column headers
            auto header = [this](char const* text, float x) {
                auto* lbl = CCLabelBMFont::create(text, "goldFont.fnt");
                lbl->setScale(0.45f);
                m_mainLayer->addChildAtPosition(lbl, Anchor::TopLeft, {x, -64.f});
            };
            header("Color", 15.f + 22.f);
            header("Label", 15.f + 105.f);
            header("From", 15.f + 205.f);
            header("To", 15.f + 265.f);
            header("Order / Delete", 15.f + 350.f);

            m_list = ScrollLayer::create({kListW, kListH});
            m_list->m_contentLayer->setLayout(ScrollLayer::createDefaultListLayout(3.f));
            m_mainLayer->addChildAtPosition(m_list, Anchor::BottomLeft, {15.f, 52.f});

            m_hint = CCLabelBMFont::create("", "chatFont.fnt", 420.f, kCCTextAlignmentCenter);
            m_hint->setScale(0.55f);
            m_mainLayer->addChildAtPosition(m_hint, Anchor::Bottom, {0.f, 44.f});

            auto* bottom = CCMenu::create();
            bottom->setContentSize({420.f, 30.f});
            bottom->setLayout(RowLayout::create()->setGap(8.f));
            m_mainLayer->addChildAtPosition(bottom, Anchor::Bottom, {0.f, 20.f});
            auto addButton = [this, bottom](char const* text, char const* bg, SEL_MenuHandler sel) {
                auto* spr = ButtonSprite::create(text, "goldFont.fnt", bg, 0.8f);
                spr->setScale(0.6f);
                bottom->addChild(CCMenuItemSpriteExtra::create(spr, this, sel));
            };
            addButton("Add Band", "GJ_button_02.png", menu_selector(BandEditorPopup::onAdd));
            addButton("Reset to Default", "GJ_button_04.png", menu_selector(BandEditorPopup::onResetDefault));
            addButton("Save", "GJ_button_01.png", menu_selector(BandEditorPopup::onSave));
            bottom->updateLayout();

            this->refresh(true);
            return true;
        }

        std::vector<BandRow>& rows() {
            return m_rows[m_cbf ? 1 : 0];
        }

        void setHint(std::string const& text, bool error) {
            m_hint->setString(text.c_str());
            m_hint->setColor(error ? ccColor3B{255, 90, 90} : ccColor3B{200, 200, 200});
        }

        void refresh(bool toTop) {
            this->setTitle(m_cbf ? "Edit CBF Bands" : "Edit Frame Window Bands");

            m_tabs->removeAllChildren();
            auto tab = [this](char const* text, bool selected, int tag) {
                auto* spr = ButtonSprite::create(text, "goldFont.fnt", selected ? "GJ_button_01.png" : "GJ_button_04.png", 0.8f);
                spr->setScale(0.5f);
                auto* btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(BandEditorPopup::onTab));
                btn->setTag(tag);
                m_tabs->addChild(btn);
            };
            tab("Frame Windows", !m_cbf, 0);
            tab("CBF Bands", m_cbf, 1);
            m_tabs->updateLayout();

            this->setHint(m_cbf ? "Widths in frames (0.25-0.5). To: a number, or + for \"and up\". Top to bottom = the HUD's order."
                                : "Windows in frames. To: empty = just From, + = From and up. Clicks that fit no band aren't counted.",
                false);

            float scroll = toTop ? 0.f : m_list->getScrollFromTop();
            auto* content = m_list->m_contentLayer;
            content->removeAllChildren();
            for (size_t i = 0; i < rows().size(); i++) content->addChild(this->makeRow(i));
            content->setContentHeight(std::max(kListH, static_cast<float>(rows().size()) * 33.f));
            content->updateLayout();
            if (toTop) m_list->scrollToTop();
            else m_list->scrollToFromTop(scroll);
        }

        TextInput* makeInput(float width, std::string const& value, char const* placeholder) {
            auto* input = TextInput::create(width, placeholder, "bigFont.fnt");
            input->setScale(0.65f);
            input->setString(value);
            return input;
        }

        CCMenuItemSpriteExtra* iconButton(char const* frame, float scale, SEL_MenuHandler sel, int tag, bool flipY = false) {
            CCNode* spr = CCSprite::createWithSpriteFrameName(frame);
            if (!spr) spr = ButtonSprite::create("?", "goldFont.fnt", "GJ_button_04.png", 0.6f);
            spr->setScale(scale);
            if (flipY) spr->setScaleY(-scale);
            auto* btn = CCMenuItemSpriteExtra::create(spr, this, sel);
            btn->setTag(tag);
            return btn;
        }

        CCNode* makeRow(size_t i) {
            auto& r = rows()[i];
            int tag = static_cast<int>(i);
            auto* row = CCNode::create();
            row->setContentSize({kListW, 30.f});
            row->setAnchorPoint({0.f, 0.f});
            row->addChild(CCLayerColor::create({0, 0, 0, static_cast<GLubyte>(i % 2 ? 70 : 40)}, kListW, 30.f));

            auto* menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            menu->setContentSize({kListW, 30.f});
            row->addChild(menu, 2);

            // color swatch
            auto* swatch = CCSprite::create("square02c_001.png");
            if (swatch) {
                swatch->setColor(r.color);
                float size = std::max(swatch->getContentSize().width, 1.f);
                swatch->setScale(20.f / size);
                auto* colorBtn = CCMenuItemSpriteExtra::create(swatch, this, menu_selector(BandEditorPopup::onColor));
                colorBtn->setTag(tag);
                colorBtn->setPosition({22.f, 15.f});
                menu->addChild(colorBtn);
            }

            // label, from, to
            auto* label = this->makeInput(120.f, r.label, "(range)");
            label->setCallback([this, i](std::string const& v) {
                if (i < rows().size()) rows()[i].label = v;
            });
            label->setPosition({105.f, 15.f});
            row->addChild(label, 1);

            auto* from = this->makeInput(70.f, r.from, "0");
            from->setFilter(m_cbf ? "0123456789." : "0123456789");
            from->setCallback([this, i](std::string const& v) {
                if (i < rows().size()) rows()[i].from = v;
            });
            from->setPosition({205.f, 15.f});
            row->addChild(from, 1);

            auto* to = this->makeInput(70.f, r.to, m_cbf ? "+" : "-");
            to->setFilter(m_cbf ? "0123456789.+" : "0123456789+");
            to->setCallback([this, i](std::string const& v) {
                if (i < rows().size()) rows()[i].to = v;
            });
            to->setPosition({265.f, 15.f});
            row->addChild(to, 1);

            // order + delete
            auto* up = this->iconButton("edit_downBtn_001.png", 0.6f, menu_selector(BandEditorPopup::onUp), tag, true);
            up->setPosition({320.f, 15.f});
            menu->addChild(up);
            auto* down = this->iconButton("edit_downBtn_001.png", 0.6f, menu_selector(BandEditorPopup::onDown), tag);
            down->setPosition({348.f, 15.f});
            menu->addChild(down);
            auto* del = this->iconButton("GJ_trashBtn_001.png", 0.45f, menu_selector(BandEditorPopup::onDelete), tag);
            del->setPosition({385.f, 15.f});
            menu->addChild(del);
            return row;
        }

        static size_t tagOf(CCObject* sender) {
            return static_cast<size_t>(std::max(0, static_cast<CCNode*>(sender)->getTag()));
        }

        void onTab(CCObject* sender) {
            bool cbf = static_cast<CCNode*>(sender)->getTag() == 1;
            if (cbf == m_cbf) return;
            m_cbf = cbf;
            this->refresh(true);
        }

        void onColor(CCObject* sender) {
            size_t i = tagOf(sender);
            if (i >= rows().size()) return;
            auto* picker = ColorPickPopup::create(rows()[i].color);
            if (!picker) return;
            Ref<BandEditorPopup> self = this;
            bool cbf = m_cbf;
            picker->setCallback([self, i, cbf](ccColor4B const& c) {
                auto& list = self->m_rows[cbf ? 1 : 0];
                if (i >= list.size()) return;
                list[i].color = {c.r, c.g, c.b};
                if (self->m_cbf == cbf) self->refresh(false);
            });
            picker->show();
        }

        void onUp(CCObject* sender) {
            size_t i = tagOf(sender);
            if (i == 0 || i >= rows().size()) return;
            std::swap(rows()[i], rows()[i - 1]);
            this->refresh(false);
        }

        void onDown(CCObject* sender) {
            size_t i = tagOf(sender);
            if (i + 1 >= rows().size()) return;
            std::swap(rows()[i], rows()[i + 1]);
            this->refresh(false);
        }

        void onDelete(CCObject* sender) {
            size_t i = tagOf(sender);
            if (i >= rows().size()) return;
            rows().erase(rows().begin() + static_cast<std::ptrdiff_t>(i));
            this->refresh(false);
        }

        void onAdd(CCObject*) {
            static constexpr std::array<ccColor3B, 8> palette{{
                {122, 118, 250}, {110, 195, 245}, {130, 230, 135}, {245, 245, 245},
                {245, 240, 110}, {245, 180, 65}, {245, 95, 75}, {255, 64, 255},
            }};
            if (rows().size() >= 16) {
                this->setHint("16 bands at most.", true);
                return;
            }
            BandRow r;
            r.from = m_cbf ? "0" : "1";
            r.to = m_cbf ? "0.5" : "";
            r.color = palette[rows().size() % palette.size()];
            rows().push_back(r);
            this->refresh(false);
            m_list->scrollToFromTop(std::max(0.f, static_cast<float>(rows().size()) * 33.f - kListH));
        }

        void onResetDefault(CCObject*) {
            rows() = rowsFrom(parseBands(defaultBandText(m_cbf), m_cbf));
            this->refresh(true);
        }

        void onSave(CCObject*) {
            std::string texts[2];
            for (int k = 0; k < 2; k++) {
                std::string error;
                if (!rowsToText(m_rows[k], k == 1, texts[k], error)) {
                    if ((k == 1) != m_cbf) {
                        m_cbf = k == 1;
                        this->refresh(true);
                    }
                    this->setHint(error, true);
                    return;
                }
            }
            for (int k = 0; k < 2; k++) Mod::get()->setSettingValue<std::string>(settingKey(k == 1), texts[k]);
            bandsChanged();
            g().markersDirty = true;
            Notification::create("Frame Perfect Counter: bands saved", NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }

        bool m_cbf = false;
        std::vector<BandRow> m_rows[2];
        CCMenu* m_tabs = nullptr;
        ScrollLayer* m_list = nullptr;
        CCLabelBMFont* m_hint = nullptr;
    };

    void openBandEditor(bool cbf) {
        auto* scene = CCDirector::get()->getRunningScene();
        if (scene && scene->getChildByID("band-editor"_spr)) return;
        if (auto* popup = BandEditorPopup::create(cbf)) popup->show();
    }
}
