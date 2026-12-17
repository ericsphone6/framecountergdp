#include "Analyzer.hpp"

#include <Geode/binding/FMODAudioEngine.hpp>
#include <algorithm>
#include <cstdint>
#include <string>

namespace fpc {

    static ccColor4F colorFor(Result const& r) {
        if (r.window == 0) return {1.f, 0.25f, 1.f, 1.f};           // only possible with CBF
        if (r.window == 1) {
            if (r.isCbfFramePerfect()) return {1.f, 0.1f, 0.45f, 1.f}; // frame perfect even with CBF
            return {1.f, 0.25f, 0.25f, 1.f};
        }
        if (r.window == 2) return {1.f, 0.6f, 0.15f, 1.f};
        if (r.window == 3) return {1.f, 0.92f, 0.2f, 1.f};
        if (r.window <= 5) return {0.35f, 1.f, 0.45f, 1.f};
        return {0.35f, 0.8f, 1.f, 1.f};
    }

    static std::string labelFor(Result const& r) {
        std::string s = r.window == 0 ? std::string("CBF") : fmt::format("{}f", r.window);
        if (r.clampL || r.clampR) s += "+";
        if (r.cbf) s += fmt::format(" {:.2f}", r.cbfWidth);
        return s;
    }

    class CounterOverlay : public CCNode {
    public:
        static CounterOverlay* create(PlayLayer* pl) {
            auto* ret = new CounterOverlay();
            if (ret->initWithLayer(pl)) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        bool initWithLayer(PlayLayer* pl) {
            if (!CCNode::init()) return false;
            m_layer = pl;
            this->setID("overlay"_spr);

            m_hud = CCLabelBMFont::create("", "bigFont.fnt");
            m_hud->setScale(0.32f);
            m_hud->setOpacity(210);
            this->addChild(m_hud);

            m_progress = CCLabelBMFont::create("", "bigFont.fnt");
            m_progress->setScale(0.33f);
            m_progress->setColor({120, 220, 255});
            m_progress->setVisible(false);
            this->addChild(m_progress);

            this->layoutLabels();
            this->scheduleUpdate();
            return true;
        }

        void layoutLabels() {
            auto win = CCDirector::get()->getWinSize();
            auto corner = settingString("hud-position");
            bool right = corner == "Top Right" || corner == "Bottom Right";
            bool bottom = corner == "Bottom Left" || corner == "Bottom Right";
            m_hud->setAnchorPoint({right ? 1.f : 0.f, bottom ? 0.f : 1.f});
            m_hud->setAlignment(right ? kCCTextAlignmentRight : kCCTextAlignmentLeft);
            m_hud->setPosition({right ? win.width - 6.f : 6.f, bottom ? 6.f : win.height - 6.f});
            m_progress->setPosition({win.width / 2.f, win.height - 34.f});
        }

        void update(float) override {
            auto& G = g();
            auto& an = Analyzer::get();
            if (!m_layer) return;

            bool running = an.running();
            m_progress->setVisible(running);
            if (running) m_progress->setString(an.progressText().c_str());

            if (G.markersDirty) {
                this->rebuildMarkers();
                m_resync = true;
            }

            auto const& set = running ? an.liveResults() : G.shown;
            auto const& rs = set.results;
            if (!settingBool("show-hud") || (rs.empty() && !running)) {
                m_hud->setVisible(false);
                return;
            }
            m_hud->setVisible(true);

            int totalFP = 0, totalCBF = 0;
            for (auto const& r : rs) {
                totalFP += r.isFramePerfect();
                totalCBF += r.isCbfFramePerfect();
            }

            if (running) {
                m_hud->setString(fmt::format("Frame Perfects: {}\nCBF Frame Perfects: {}\nJumps counted: {}", totalFP,
                    totalCBF, rs.size()).c_str());
                m_resync = true;
                return;
            }

            // live play: count the windows you've passed in this attempt
            if (m_resync || G.tick < m_lastTick) {
                m_resync = false;
                m_next = 0;
                m_passedFP = m_passedCBF = 0;
                while (m_next < rs.size() && rs[m_next].tick <= G.tick) {
                    m_passedFP += rs[m_next].isFramePerfect();
                    m_passedCBF += rs[m_next].isCbfFramePerfect();
                    m_next++;
                }
            }
            bool ding = false;
            while (m_next < rs.size() && rs[m_next].tick <= G.tick) {
                auto const& r = rs[m_next];
                m_passedFP += r.isFramePerfect();
                m_passedCBF += r.isCbfFramePerfect();
                if ((r.isFramePerfect() && settingBool("ding-frame-perfects")) ||
                    (r.isCbfFramePerfect() && settingBool("ding-cbf-frame-perfects"))) {
                    ding = true;
                }
                m_next++;
            }
            m_lastTick = G.tick;
            if (ding) {
                if (auto* fmod = FMODAudioEngine::sharedEngine()) fmod->playEffect(settingString("ding-sound"));
            }

            m_hud->setString(fmt::format("Frame Perfects: {}/{}\nCBF Frame Perfects: {}/{}", m_passedFP, totalFP,
                m_passedCBF, totalCBF).c_str());
        }

        // Window bands drawn into the level itself, so they scroll with the camera.
        void rebuildMarkers() {
            auto& G = g();
            G.markersDirty = false;
            if (m_markers) {
                m_markers->removeFromParent();
                m_markers = nullptr;
            }
            this->layoutLabels();
            if (!m_layer || !m_layer->m_objectLayer || !settingBool("show-markers")) return;
            if (G.shown.results.empty()) return;

            m_markers = CCNode::create();
            m_markers->setID("markers"_spr);
            m_layer->m_objectLayer->addChild(m_markers, 9999);

            auto* draw = CCDrawNode::create();
            m_markers->addChild(draw);

            int maxWindow = static_cast<int>(settingInt("marker-max-window"));
            bool labels = settingBool("show-labels");
            constexpr float halfH = 17.f;

            for (auto const& r : G.shown.results) {
                if (r.desync) continue;
                if (r.window > maxWindow && !r.isCbfFramePerfect()) continue;
                auto col = colorFor(r);
                float x0 = std::min(r.xL, r.xR);
                float x1 = std::max(r.xL, r.xR);
                if (x1 - x0 < 2.f) {
                    float mid = (x0 + x1) / 2.f;
                    x0 = mid - 1.f;
                    x1 = mid + 1.f;
                }
                CCPoint verts[4] = {{x0, r.y - halfH}, {x1, r.y - halfH}, {x1, r.y + halfH}, {x0, r.y + halfH}};
                draw->drawPolygon(verts, 4, ccColor4F{col.r, col.g, col.b, 0.28f}, 0.6f, ccColor4F{col.r, col.g, col.b, 0.9f});
                draw->drawSegment({r.x, r.y - halfH - 5.f}, {r.x, r.y + halfH + 5.f}, 0.6f, ccColor4F{1.f, 1.f, 1.f, 0.85f});

                if (labels) {
                    auto* lbl = CCLabelBMFont::create(labelFor(r).c_str(), "bigFont.fnt");
                    lbl->setScale(0.26f);
                    lbl->setColor({static_cast<GLubyte>(col.r * 255), static_cast<GLubyte>(col.g * 255),
                        static_cast<GLubyte>(col.b * 255)});
                    lbl->setPosition({(x0 + x1) / 2.f, r.y + halfH + 10.f});
                    m_markers->addChild(lbl);
                }
            }
        }

        void detach() {
            if (m_markers) {
                m_markers->removeFromParent();
                m_markers = nullptr;
            }
            m_layer = nullptr;
        }

    private:
        PlayLayer* m_layer = nullptr;
        CCLabelBMFont* m_hud = nullptr;
        CCLabelBMFont* m_progress = nullptr;
        CCNode* m_markers = nullptr;
        size_t m_next = 0;
        uint32_t m_lastTick = 0;
        int m_passedFP = 0;
        int m_passedCBF = 0;
        bool m_resync = true;
    };

    static CounterOverlay* s_overlay = nullptr;

    void overlayAttach(PlayLayer* pl) {
        auto* overlay = CounterOverlay::create(pl);
        if (!overlay) return;
        pl->addChild(overlay, 10000);
        s_overlay = overlay;
    }

    void overlayDetach() {
        if (s_overlay) s_overlay->detach();
        s_overlay = nullptr;
    }

    void markersRebuild(PlayLayer*) {
        g().markersDirty = true;
    }
}
