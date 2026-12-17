#include "Analyzer.hpp"
#include "Playback.hpp"

#include <Geode/binding/FMODAudioEngine.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace fpc {

    // ============================================================ click ring
    // Pops up on the player the moment a tight jump happens: an expanding ring and the
    // window size, in the same color as its row in the HUD.

    class ClickRing : public CCNode {
    public:
        static ClickRing* create(ccColor4F color, std::string const& text) {
            auto* ret = new ClickRing();
            if (ret->initRing(color, text)) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        bool initRing(ccColor4F color, std::string const& text) {
            if (!CCNode::init()) return false;
            m_color = color;
            m_draw = CCDrawNode::create();
            this->addChild(m_draw);
            m_label = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
            m_label->setScale(0.42f);
            m_label->setColor({static_cast<GLubyte>(color.r * 255), static_cast<GLubyte>(color.g * 255),
                static_cast<GLubyte>(color.b * 255)});
            m_label->setPosition({0.f, 24.f});
            this->addChild(m_label);
            this->scheduleUpdate();
            this->update(0.f);
            return true;
        }

        void update(float dt) override {
            constexpr float duration = 0.55f;
            m_time += dt;
            float k = std::min(m_time / duration, 1.f);
            float ease = 1.f - (1.f - k) * (1.f - k);
            float radius = 7.f + 38.f * ease;
            float alpha = 1.f - k;

            m_draw->clear();
            constexpr int n = 40;
            std::array<CCPoint, n> pts;
            for (int i = 0; i < n; i++) {
                float a = 6.2831853f * static_cast<float>(i) / n;
                pts[i] = CCPoint(std::cos(a) * radius, std::sin(a) * radius);
            }
            m_draw->drawPolygon(pts.data(), n, ccColor4F{0.f, 0.f, 0.f, 0.f}, 2.2f * (1.f - k) + 0.6f,
                ccColor4F{m_color.r, m_color.g, m_color.b, alpha});
            m_draw->drawDot({0.f, 0.f}, 3.5f * (1.f - k) + 0.1f, ccColor4F{m_color.r, m_color.g, m_color.b, alpha});
            m_label->setOpacity(static_cast<GLubyte>(255 * alpha));
            m_label->setPositionY(24.f + 18.f * ease);

            if (m_time >= duration) this->removeFromParentAndCleanup(true);
        }

    private:
        ccColor4F m_color{};
        CCDrawNode* m_draw = nullptr;
        CCLabelBMFont* m_label = nullptr;
        float m_time = 0.f;
    };

    // ============================================================ HUD categories

    struct HudRow {
        std::string name;
        ccColor3B color;
        int passed = 0;
        int total = 0;
    };

    static ccColor3B toColor3(ccColor4F c) {
        return {static_cast<GLubyte>(c.r * 255), static_cast<GLubyte>(c.g * 255), static_cast<GLubyte>(c.b * 255)};
    }

    // Frame window rows: CBF-only, 1-frame, 2-frame, 3-frame, 4+ frame
    static int frameRow(Result const& r) {
        if (r.desync) return -1;
        return std::clamp(r.window, 0, 4);
    }

    // CBF band rows (sub-frame width)
    static constexpr std::array<float, 7> kBandEdges{0.25f, 0.5f, 0.75f, 1.f, 1.5f, 2.f, 1e9f};
    static int bandRow(Result const& r) {
        if (r.desync || !r.cbf) return -1;
        for (size_t i = 0; i < kBandEdges.size(); i++) {
            if (r.cbfWidth < kBandEdges[i]) return static_cast<int>(i);
        }
        return static_cast<int>(kBandEdges.size()) - 1;
    }

    static std::vector<HudRow> makeRows(bool frames, bool bands) {
        std::vector<HudRow> rows;
        if (frames) {
            rows.push_back({"CBF-only", toColor3({1.f, 0.25f, 1.f, 1.f})});
            rows.push_back({"1-frame", toColor3({1.f, 0.25f, 0.25f, 1.f})});
            rows.push_back({"2-frame", toColor3({1.f, 0.6f, 0.15f, 1.f})});
            rows.push_back({"3-frame", toColor3({1.f, 0.92f, 0.2f, 1.f})});
            rows.push_back({"4+ frame", toColor3({0.35f, 1.f, 0.45f, 1.f})});
        }
        if (bands) {
            rows.push_back({"<0.25f CBF", {255, 64, 255}});
            rows.push_back({"0.25-0.50f", {255, 40, 140}});
            rows.push_back({"0.50-0.75f", {255, 64, 64}});
            rows.push_back({"0.75-1.00f", {255, 130, 40}});
            rows.push_back({"1.00-1.50f", {255, 200, 50}});
            rows.push_back({"1.50-2.00f", {200, 255, 80}});
            rows.push_back({"2.00f+", {90, 255, 120}});
        }
        return rows;
    }

    // ============================================================ overlay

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

            m_hudRoot = CCNode::create();
            this->addChild(m_hudRoot);

            m_progress = CCLabelBMFont::create("", "bigFont.fnt");
            m_progress->setScale(0.33f);
            m_progress->setColor({120, 220, 255});
            m_progress->setVisible(false);
            this->addChild(m_progress);

            this->scheduleUpdate();
            return true;
        }

        void update(float) override {
            auto& G = g();
            auto& an = Analyzer::get();
            if (!m_layer) return;

            bool counting = an.running();
            m_progress->setVisible(counting);
            if (counting) {
                auto win = CCDirector::get()->getWinSize();
                m_progress->setPosition({win.width / 2.f, win.height - 34.f});
                m_progress->setString(an.progressText().c_str());
            }

            if (G.markersDirty) {
                this->rebuildMarkers();
                m_resync = true;
            }

            this->updateHitborders();
            this->updateDecoration();

            auto const& set = counting ? an.liveResults() : G.shown;
            this->updateHud(set, counting);
            if (!counting) this->updateTrajectories(set);
            else if (m_trajDraw) m_trajDraw->clear();
        }

        void detach() {
            this->restoreDecoration();
            if (m_markers) {
                m_markers->removeFromParent();
                m_markers = nullptr;
            }
            if (m_trajDraw) {
                m_trajDraw->removeFromParent();
                m_trajDraw = nullptr;
            }
            m_layer = nullptr;
        }

    private:
        // -------------------------------------------------------- HUD + passing

        void updateHud(ResultSet const& set, bool counting) {
            auto& G = g();
            auto const& rs = set.results;
            auto mode = settingString("hud-mode");
            bool frames = mode != "CBF Bands";
            bool bands = mode != "Frame Windows";

            if (m_resync || G.tick < m_lastTick || counting || mode != m_mode) {
                m_resync = false;
                m_mode = mode;
                m_rows = makeRows(frames, bands);
                m_next = 0;
                for (auto const& r : rs) this->tally(r, frames, bands, true);
                if (!counting) {
                    while (m_next < rs.size() && rs[m_next].tick <= G.tick) {
                        this->tally(rs[m_next], frames, bands, false);
                        m_next++;
                    }
                }
            }

            if (!counting) {
                int sound = 0;
                while (m_next < rs.size() && rs[m_next].tick <= G.tick) {
                    auto const& r = rs[m_next];
                    this->tally(r, frames, bands, false);
                    this->onPassed(r);
                    int s = windowSound(r);
                    if (s == 1 || (s == 2 && sound == 0)) sound = s; // the bell wins
                    m_next++;
                }
                if (sound != 0) {
                    if (auto* fmod = FMODAudioEngine::sharedEngine()) {
                        fmod->playEffect(sound == 1 ? "bell.mp3"_spr : "ding.mp3"_spr);
                    }
                }
                m_lastTick = G.tick;
            }

            bool show = settingBool("show-hud") && (!rs.empty() || counting);
            m_hudRoot->setVisible(show);
            if (!show) return;
            this->layoutRows(counting);
        }

        void tally(Result const& r, bool frames, bool bands, bool total) {
            int offset = 0;
            if (frames) {
                int row = frameRow(r);
                if (row >= 0) (total ? m_rows[row].total : m_rows[row].passed)++;
                offset = 5;
            }
            if (bands) {
                int row = bandRow(r);
                if (row >= 0) (total ? m_rows[offset + row].total : m_rows[offset + row].passed)++;
            }
        }

        void layoutRows(bool counting) {
            auto win = CCDirector::get()->getWinSize();
            auto corner = settingString("hud-position");
            bool right = corner == "Top Right" || corner == "Bottom Right";
            bool bottom = corner == "Bottom Left" || corner == "Bottom Right";
            constexpr float lineH = 11.f;

            std::vector<HudRow const*> visible;
            for (auto const& row : m_rows) {
                if (row.total > 0) visible.push_back(&row);
            }
            while (m_labels.size() < visible.size()) {
                auto* lbl = CCLabelBMFont::create("", "bigFont.fnt");
                lbl->setScale(0.32f);
                m_hudRoot->addChild(lbl);
                m_labels.push_back(lbl);
            }
            for (size_t i = 0; i < m_labels.size(); i++) {
                auto* lbl = m_labels[i];
                if (i >= visible.size()) {
                    lbl->setVisible(false);
                    continue;
                }
                auto const* row = visible[i];
                lbl->setVisible(true);
                lbl->setColor(row->color);
                lbl->setOpacity(row->passed > 0 || counting ? 255 : 150);
                lbl->setString((counting ? fmt::format("{}  {}", row->name, row->total)
                                         : fmt::format("{}  {}/{}", row->name, row->passed, row->total)).c_str());
                lbl->setAnchorPoint({right ? 1.f : 0.f, bottom ? 0.f : 1.f});
                float y = bottom ? 6.f + lineH * static_cast<float>(visible.size() - 1 - i)
                                 : win.height - 6.f - lineH * static_cast<float>(i);
                lbl->setPosition({right ? win.width - 6.f : 6.f, y});
            }
        }

        // a counted jump was just played: click ring on the player
        void onPassed(Result const& r) {
            if (r.desync || !settingBool("click-markers") || !m_layer || !m_layer->m_objectLayer) return;
            int maxWindow = static_cast<int>(settingInt("marker-max-window"));
            if (r.window > maxWindow && !r.isCbfFramePerfect()) return;
            auto* player = r.p2 && m_layer->m_player2 ? m_layer->m_player2 : m_layer->m_player1;
            if (!player || !player->getParent()) return;
            auto world = player->getParent()->convertToWorldSpace(player->getPosition());
            auto pos = m_layer->m_objectLayer->convertToNodeSpace(world);
            if (auto* ring = ClickRing::create(windowColor(r), windowLabel(r))) {
                ring->setPosition(pos);
                ring->setID("click-ring"_spr);
                m_layer->m_objectLayer->addChild(ring, 10001);
            }
        }

        // -------------------------------------------------------- trajectories

        void updateTrajectories(ResultSet const& set) {
            if (!m_layer || !m_layer->m_objectLayer) return;
            bool want = settingBool("show-trajectories") && !set.paths.empty() && set.paths.size() == set.results.size();
            if (!want) {
                if (m_trajDraw) m_trajDraw->clear();
                return;
            }
            if (!m_trajDraw) {
                m_trajDraw = CCDrawNode::create();
                m_trajDraw->setID("trajectories"_spr);
                m_layer->m_objectLayer->addChild(m_trajDraw, 9998);
            }
            m_trajDraw->clear();
            if (!m_layer->m_player1) return;
            float px = m_layer->m_player1->getPositionX();
            int maxWindow = static_cast<int>(settingInt("marker-max-window"));

            for (size_t i = 0; i < set.results.size(); i++) {
                auto const& r = set.results[i];
                if (r.desync || (r.window > maxWindow && !r.isCbfFramePerfect())) continue;
                if (r.x < px - 40.f || r.x > px + 520.f) continue;
                if (r.tick <= g().tick && r.x < px) continue; // already played
                auto const& rp = set.paths[i];
                ccColor4F ok{1.f, 0.9f, 0.15f, 0.95f};
                ccColor4F bad{1.f, 0.3f, 0.3f, 0.75f};
                this->drawPath(rp.early, ok, false);
                this->drawPath(rp.late, ok, false);
                this->drawPath(rp.earlyFail, bad, true);
                this->drawPath(rp.lateFail, bad, true);
            }
        }

        void drawPath(std::vector<CCPoint> const& path, ccColor4F color, bool deathMark) {
            if (path.size() < 2) return;
            for (size_t i = 2; i < path.size(); i += 2) {
                m_trajDraw->drawSegment(path[i - 2], path[i], 0.9f, color);
            }
            if (path.size() % 2 == 0) m_trajDraw->drawSegment(path[path.size() - 2], path.back(), 0.9f, color);
            if (deathMark) {
                auto e = path.back();
                constexpr float s = 5.f;
                m_trajDraw->drawSegment({e.x - s, e.y - s}, {e.x + s, e.y + s}, 1.1f, color);
                m_trajDraw->drawSegment({e.x - s, e.y + s}, {e.x + s, e.y - s}, 1.1f, color);
            }
        }

        // -------------------------------------------------------- hitborders
        // GD's own hitbox drawing (the practice mode one): hazards red, solids blue,
        // orbs/pads/portals green.

        void updateHitborders() {
            if (!m_layer) return;
            if (settingBool("hitborders")) {
                m_layer->m_isDebugDrawEnabled = true;
                if (m_layer->m_debugDrawNode) m_layer->m_debugDrawNode->setVisible(true);
                m_layer->updateDebugDraw();
                m_forcedDebug = true;
            } else if (m_forcedDebug) {
                m_forcedDebug = false;
                m_layer->m_isDebugDrawEnabled = false;
                if (m_layer->m_debugDrawNode) m_layer->m_debugDrawNode->clear();
                m_layer->updateDebugDrawSettings(); // back to GD's own practice-mode setting
            }
        }

        // Hide everything in the level except players, hitboxes and the counter's own visuals
        bool isProtected(CCNode* child) {
            auto* L = m_layer;
            for (CCNode* keep : {static_cast<CCNode*>(L->m_player1), static_cast<CCNode*>(L->m_player2),
                     static_cast<CCNode*>(L->m_debugDrawNode), static_cast<CCNode*>(L->m_debugDrawNode2)}) {
                if (!keep) continue;
                if (keep == child || keep->getParent() == child) return true;
            }
            return std::string(child->getID()).starts_with(GEODE_MOD_ID);
        }

        void updateDecoration() {
            if (!m_layer || !m_layer->m_objectLayer) return;
            if (!settingBool("hide-decoration")) {
                this->restoreDecoration();
                return;
            }
            if (++m_decoFrame % 15 != 1) return; // a few times a second is plenty
            for (auto* child : CCArrayExt<CCNode*>(m_layer->m_objectLayer->getChildren())) {
                if (!child->isVisible() || this->isProtected(child)) continue;
                child->setVisible(false);
                m_hidden.push_back(child);
            }
        }

        void restoreDecoration() {
            for (auto& node : m_hidden) {
                if (node) node->setVisible(true);
            }
            m_hidden.clear();
        }

        // -------------------------------------------------------- window bands
        // drawn into the level itself, so they scroll with the camera

        void rebuildMarkers() {
            auto& G = g();
            G.markersDirty = false;
            if (m_markers) {
                m_markers->removeFromParent();
                m_markers = nullptr;
            }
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
                auto col = windowColor(r);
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
                    auto* lbl = CCLabelBMFont::create(windowLabel(r).c_str(), "bigFont.fnt");
                    lbl->setScale(0.26f);
                    lbl->setColor(toColor3(col));
                    lbl->setPosition({(x0 + x1) / 2.f, r.y + halfH + 10.f});
                    m_markers->addChild(lbl);
                }
            }
        }

        PlayLayer* m_layer = nullptr;
        CCNode* m_hudRoot = nullptr;
        std::vector<CCLabelBMFont*> m_labels;
        std::vector<HudRow> m_rows;
        std::string m_mode;
        CCLabelBMFont* m_progress = nullptr;
        CCNode* m_markers = nullptr;
        CCDrawNode* m_trajDraw = nullptr;
        std::vector<geode::Ref<CCNode>> m_hidden;
        int m_decoFrame = 0;
        bool m_forcedDebug = false;
        size_t m_next = 0;
        uint32_t m_lastTick = 0;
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
