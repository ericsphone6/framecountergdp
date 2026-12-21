#include "Analyzer.hpp"
#include "Playback.hpp"
#include "MacroRecorder.hpp"
#include "Render.hpp"

#include <Geode/binding/FMODAudioEngine.hpp>
#include <unordered_map>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

// The in-game look follows the frame window counter videos: a colored count per window
// tier in the top-left whose number flashes white with a soft glow every time one is
// passed, a ring with the window number left of it on every counted click, the run's
// percent and raw precision in the bottom-left, and a thin line along the player's path.

namespace fpc {

    static constexpr ccBlendFunc kAlphaBlend{GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA};
    static constexpr ccBlendFunc kAddBlend{GL_SRC_ALPHA, GL_ONE};

    static CCDrawNode* makeDrawNode(ccBlendFunc blend) {
        auto* d = CCDrawNode::create();
        d->m_sBlendFunc = blend; // the default expects premultiplied colors
        return d;
    }

    static ccColor4F to4F(ccColor3B c, float a) {
        return {c.r / 255.f, c.g / 255.f, c.b / 255.f, a};
    }

    static ccColor3B mix(ccColor3B a, ccColor3B b, float t) {
        auto ch = [t](GLubyte x, GLubyte y) {
            return static_cast<GLubyte>(std::lround(x + (static_cast<float>(y) - x) * t));
        };
        return {ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b)};
    }

    static constexpr ccColor3B kWhite{255, 255, 255};

    // one of the mod's sounds at a pitch (1 = normal), at the game's sound effect volume
    static void playModSound(char const* file, float pitch) {
        auto* engine = FMODAudioEngine::sharedEngine();
        if (!engine) return;
#ifndef GEODE_IS_IOS // (mods can't call FMOD directly on iOS: plain sound there)
        if (std::fabs(pitch - 1.f) > 0.001f && engine->m_system) {
            static std::unordered_map<std::string, FMOD::Sound*> cache;
            auto& snd = cache[file];
            if (!snd) {
                auto path = CCFileUtils::sharedFileUtils()->fullPathForFilename(file, false);
                FMOD::Sound* made = nullptr;
                if (engine->m_system->createSound(path.c_str(), FMOD_DEFAULT, nullptr, &made) == FMOD_OK) snd = made;
            }
            FMOD::Channel* ch = nullptr;
            if (snd && engine->m_system->playSound(snd, nullptr, true, &ch) == FMOD_OK && ch) {
                ch->setPitch(pitch); // playback rate: lower = deeper (and a little longer)
                ch->setVolume(engine->m_sfxVolume);
                ch->setPaused(false);
                return;
            }
        }
#endif
        engine->playEffect(file);
    }

    // GD's CCDrawNode::drawDot draws a square, and drawSegment has square ends, so
    // everything round here is built from polygons.
    static constexpr int kCircleSides = 40;

    static void circlePoints(std::array<CCPoint, kCircleSides>& pts, float rx, float ry) {
        for (int i = 0; i < kCircleSides; i++) {
            float a = 6.2831853f * static_cast<float>(i) / kCircleSides;
            pts[i] = CCPoint(std::cos(a) * rx, std::sin(a) * ry);
        }
    }

    static void fillEllipse(CCDrawNode* d, float rx, float ry, ccColor4F color) {
        std::array<CCPoint, kCircleSides> pts;
        circlePoints(pts, rx, ry);
        d->drawPolygon(pts.data(), kCircleSides, color, 0.f, ccColor4F{0.f, 0.f, 0.f, 0.f});
    }

    // Soft glow: nested ellipses, faint at the edge and brighter towards the middle
    static void drawGlow(CCDrawNode* d, float rx, float ry, ccColor3B color, float strength) {
        d->clear();
        if (strength <= 0.01f) return;
        constexpr int layers = 14;
        for (int i = 0; i < layers; i++) {
            float t = 1.f - static_cast<float>(i) / layers; // 1 .. 1/layers
            fillEllipse(d, rx * t, ry * t, to4F(color, 0.05f * strength));
        }
    }

    // A ring as a strip of quads (no overlaps), a dark rim under the color
    static void ringStrip(CCDrawNode* d, float inner, float outer, ccColor4F color) {
        std::array<CCPoint, kCircleSides> in, out;
        circlePoints(in, inner, inner);
        circlePoints(out, outer, outer);
        for (int i = 0; i < kCircleSides; i++) {
            int j = (i + 1) % kCircleSides;
            CCPoint quad[4] = {in[i], out[i], out[j], in[j]};
            d->drawPolygon(quad, 4, color, 0.f, ccColor4F{0.f, 0.f, 0.f, 0.f});
        }
    }

    static void drawRing(CCDrawNode* d, float radius, float width, ccColor3B color) {
        ringStrip(d, radius - width / 2.f - 0.9f, radius + width / 2.f + 0.9f, ccColor4F{0.03f, 0.03f, 0.05f, 1.f});
        ringStrip(d, radius - width / 2.f, radius + width / 2.f, to4F(color, 1.f));
    }

    // ============================================================ click ring
    // Stays where the click happened; the window number sits to its left.

    class RingMarker : public CCNode {
    public:
        static RingMarker* create(ccColor3B color, std::string const& text, bool showNumber) {
            auto* ret = new RingMarker();
            if (ret->initRing(color, text, showNumber)) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        bool initRing(ccColor3B color, std::string const& text, bool showNumber) {
            if (!CCNode::init()) return false;
            constexpr float radius = 10.f;
            constexpr float width = 3.4f;
            auto* draw = makeDrawNode(kAlphaBlend);
            fillEllipse(draw, radius - width / 2.f - 0.9f, radius - width / 2.f - 0.9f, ccColor4F{0.f, 0.f, 0.f, 0.22f});
            drawRing(draw, radius, width, color);
            this->addChild(draw);
            if (showNumber) {
                auto* lbl = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
                lbl->setScale(0.36f);
                lbl->setColor(color);
                lbl->setAnchorPoint({1.f, 0.5f});
                lbl->setPosition({-radius - width / 2.f - 3.f, 0.f});
                this->addChild(lbl);
            }
            this->setScale(1.35f);
            this->scheduleUpdate();
            return true;
        }

        void update(float dt) override {
            // quick pop in
            m_time += dt;
            float k = std::min(m_time / 0.12f, 1.f);
            float ease = 1.f - (1.f - k) * (1.f - k);
            this->setScale(1.35f - 0.35f * ease);
            if (k >= 1.f) this->unscheduleUpdate();
        }

    private:
        float m_time = 0.f;
    };

    // ============================================================ HUD rows

    struct HudRow {
        std::string name;
        ccColor3B color;
        int passed = 0;
        int total = 0;
        int shown = -1;       // value on screen (-1 = not drawn yet)
        float pulse = 99.f;   // seconds since the last glow pulse
        bool glowing = false;
        CCLabelBMFont* nameLabel = nullptr;
        CCLabelBMFont* numLabel = nullptr;
        CCDrawNode* glow = nullptr;
        std::vector<CCLabelBMFont*> bloom; // faint copies around the number: a glow shaped like the digits
    };

    // where the bloom copies sit around the number (unit circle, two rings)
    static constexpr int kBloomCopies = 12;

    static constexpr float kPulseTime = 0.45f;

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

            m_cbfPopup = CCLabelBMFont::create("", "bigFont.fnt");
            m_cbfPopup->setAnchorPoint({0.f, 0.5f});
            m_cbfPopup->setVisible(false);
            this->addChild(m_cbfPopup);

            m_percentLabel = CCLabelBMFont::create("", "bigFont.fnt");
            m_precisionLabel = CCLabelBMFont::create("", "bigFont.fnt");
            m_precisionCbfLabel = CCLabelBMFont::create("", "bigFont.fnt");
            m_precisionCbfLabel->setColor({160, 160, 160});
            for (auto* lbl : {m_percentLabel, m_precisionLabel, m_precisionCbfLabel}) {
                lbl->setVisible(false);
                this->addChild(lbl);
            }

            m_recLabel = CCLabelBMFont::create("", "bigFont.fnt");
            m_recLabel->setAnchorPoint({1.f, 1.f});
            m_recLabel->setScale(0.4f);
            m_recLabel->setColor({255, 70, 70});
            m_recLabel->setVisible(false);
            this->addChild(m_recLabel);

            m_progress = CCLabelBMFont::create("", "bigFont.fnt");
            m_progress->setScale(0.33f);
            m_progress->setColor({120, 220, 255});
            m_progress->setVisible(false);
            this->addChild(m_progress);

            this->scheduleUpdate();
            return true;
        }

        void update(float dt) override {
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
                this->rebuildBands();
                m_resync = true;
            }

            // macro recorder: REC in the top-right corner
            bool rec = macrorec::active();
            m_recLabel->setVisible(rec);
            if (rec) {
                m_recTime += dt;
                auto win = CCDirector::get()->getWinSize();
                m_recLabel->setPosition({win.width - 6.f, win.height - 6.f});
                m_recLabel->setString(fmt::format("REC  {} inputs", macrorec::inputCount()).c_str());
                m_recLabel->setOpacity(static_cast<GLubyte>(170.f + 85.f * std::cos(m_recTime * 4.f)));
            }

            this->updateHitborders();
            this->updateDecoration();

            auto const& set = counting ? an.liveResults() : G.shown;
            this->updateHud(set, counting, dt);
            this->updateRings();
            this->updatePath(counting);
            this->updateBottom(set, counting);
            this->updateCbfPopup(dt);
            if (!counting) this->updateTrajectories(set);
            else if (m_trajDraw) m_trajDraw->clear();
        }

        void detach() {
            this->restoreDecoration();
            this->clearRings();
            if (m_bands) m_bands->removeFromParent();
            if (m_trajDraw) m_trajDraw->removeFromParent();
            if (m_pathDraw) m_pathDraw->removeFromParent();
            m_bands = nullptr;
            m_trajDraw = nullptr;
            m_pathDraw = nullptr;
            m_layer = nullptr;
        }

    private:
        float hudScale() const {
            return static_cast<float>(std::clamp(settingFloat("hud-scale"), 0.3, 3.0));
        }

        // -------------------------------------------------------- rows

        void buildRows(bool frames, bool bands) {
            m_hudRoot->removeAllChildren();
            m_rows.clear();
            if (frames) {
                for (auto const& b : frameBands()) m_rows.push_back({fmt::format("{}:", b.label), b.color});
            }
            if (bands) {
                for (auto const& b : cbfBands()) m_rows.push_back({fmt::format("{}:", b.label), b.color});
            }
            for (auto& row : m_rows) {
                row.glow = makeDrawNode(kAddBlend);
                m_hudRoot->addChild(row.glow, 0);
                row.nameLabel = CCLabelBMFont::create(row.name.c_str(), "bigFont.fnt");
                row.nameLabel->setColor(row.color);
                row.nameLabel->setAnchorPoint({0.f, 0.5f});
                m_hudRoot->addChild(row.nameLabel, 1);
                row.numLabel = CCLabelBMFont::create("0", "bigFont.fnt");
                row.numLabel->setColor(row.color);
                row.numLabel->setAnchorPoint({0.f, 0.5f});
                m_hudRoot->addChild(row.numLabel, 2);
                for (int k = 0; k < kBloomCopies; k++) {
                    auto* copy = CCLabelBMFont::create("0", "bigFont.fnt");
                    copy->setAnchorPoint({0.f, 0.5f});
                    copy->m_blendFunc = kAddBlend; // light adds up: it glows
                    copy->setVisible(false);
                    m_hudRoot->addChild(copy, 1);
                    row.bloom.push_back(copy);
                }
            }
        }

        void tally(Result const& r, bool total) {
            int offset = 0;
            if (m_frames) {
                int tier = windowTier(r);
                if (tier >= 0) (total ? m_rows[tier].total : m_rows[tier].passed)++;
                offset = tierCount();
            }
            if (m_bandsOn) {
                int row = cbfBandOf(r);
                if (row >= 0) (total ? m_rows[offset + row].total : m_rows[offset + row].passed)++;
            }
            if (!total) {
                m_precision += clickPrecision(r, false);
                m_precisionCbf += clickPrecision(r, true);
            }
        }

        // -------------------------------------------------------- HUD + passing

        void updateHud(ResultSet const& set, bool counting, float dt) {
            auto& G = g();
            auto const& rs = set.results;
            auto mode = fmt::format("{}#{}", settingString("hud-mode"), bandsVersion());

            bool reset = G.tick < m_lastTick;
            if (reset) {
                // new attempt (or a checkpoint): the rings and the path start over
                this->clearRings();
                m_trail.clear();
            }

            if (m_resync || reset || counting || mode != m_mode) {
                bool rebuild = mode != m_mode || m_rows.empty();
                m_resync = false;
                m_mode = mode;
                auto hudMode = settingString("hud-mode");
                m_frames = hudMode != "CBF Bands";
                m_bandsOn = hudMode != "Frame Windows";
                if (rebuild) this->buildRows(m_frames, m_bandsOn);
                for (auto& row : m_rows) {
                    row.passed = 0;
                    row.total = 0;
                    if (!counting) row.shown = -1; // jump to the new value without a pulse
                }
                m_precision = 0.0;
                m_precisionCbf = 0.0;
                m_next = 0;
                for (auto const& r : rs) this->tally(r, true);
                if (!counting) {
                    while (m_next < rs.size() && rs[m_next].tick <= G.tick) {
                        this->tally(rs[m_next], false);
                        m_next++;
                    }
                }
            }

            if (!counting) {
                int sound = 0;
                float pitch = 0.f; // the ding for the tightest window this frame
                while (m_next < rs.size() && rs[m_next].tick <= G.tick) {
                    auto const& r = rs[m_next];
                    this->tally(r, false);
                    this->onPassed(r);
                    int s = windowSound(r);
                    if (s == 1 || (s == 2 && sound == 0)) sound = s; // the bell wins
                    if (s == 2) {
                        float p = dingPitch(r);
                        pitch = pitch > 0.f ? std::min(pitch, p) : p;
                    }
                    m_next++;
                }
                if (sound != 0) {
                    float p = sound == 2 && pitch > 0.f ? pitch : 1.f;
                    render::soundEvent(sound, p); // mixed into a render afterwards
                    playModSound(sound == 1 ? "bell.mp3"_spr : "ding.mp3"_spr, p);
                }
                m_lastTick = G.tick;
            }

            bool show = settingBool("show-hud") && (!rs.empty() || counting);
            m_hudRoot->setVisible(show);
            if (!show) return;
            this->layoutRows(counting, dt);
        }

        void layoutRows(bool counting, float dt) {
            auto win = CCDirector::get()->getWinSize();
            auto corner = settingString("hud-position");
            bool right = corner == "Top Right" || corner == "Bottom Right";
            bool bottom = corner == "Bottom Left" || corner == "Bottom Right";
            bool glowOn = settingBool("hud-glow");
            float s = hudScale();
            float textScale = 0.44f * s;
            float spacing = 22.f * s;

            float nameW = 0.f;
            for (auto& row : m_rows) {
                row.nameLabel->setScale(textScale);
                nameW = std::max(nameW, row.nameLabel->getScaledContentSize().width);
            }
            float numX = nameW + 14.f * s;
            float blockW = numX + 46.f * s;
            float x0 = right ? win.width - 5.f - blockW : 5.f;
            float top = bottom ? 5.f + spacing * static_cast<float>(m_rows.size()) : win.height - 5.f;
            m_hudX = x0;
            m_hudNumX = x0 + numX;
            m_hudTop = top;
            m_hudSpacing = spacing;

            for (size_t i = 0; i < m_rows.size(); i++) {
                auto& row = m_rows[i];
                int value = counting ? row.total : row.passed;
                if (row.shown >= 0 && value > row.shown) row.pulse = 0.f; // a new one: glow
                if (row.shown != value) {
                    auto text = std::to_string(value);
                    row.numLabel->setString(text.c_str());
                    for (auto* copy : row.bloom) copy->setString(text.c_str());
                    row.shown = value;
                }
                row.pulse += dt;

                float y = top - spacing * (static_cast<float>(i) + 0.5f);
                row.nameLabel->setPosition({x0, y});

                float f = glowOn ? std::max(0.f, 1.f - row.pulse / kPulseTime) : 0.f;
                f = f * std::sqrt(f); // bright for a moment, then eases out
                row.numLabel->setColor(mix(row.color, kWhite, f));
                row.numLabel->setScale(textScale * (1.f + 0.12f * f));
                row.numLabel->setPosition({x0 + numX, y});

                if (f > 0.f || row.glowing) {
                    auto size = row.numLabel->getScaledContentSize();
                    float h = std::max(size.height, 1.f);
                    // soft halo behind the number
                    row.glow->setPosition({x0 + numX + size.width / 2.f, y});
                    drawGlow(row.glow, size.width / 2.f + h * 0.55f, h * 0.75f, mix(row.color, kWhite, 0.55f), f);
                    // and faint copies of the number around it, added together
                    auto bloomColor = mix(row.color, kWhite, 0.6f);
                    float numScale = textScale * (1.f + 0.12f * f);
                    for (int k = 0; k < kBloomCopies; k++) {
                        auto* copy = row.bloom[static_cast<size_t>(k)];
                        bool on = f > 0.f;
                        copy->setVisible(on);
                        if (!on) continue;
                        float ring = k < 8 ? 1.f : 2.f;
                        float a = 6.2831853f * static_cast<float>(k % 8) / 8.f + (k < 8 ? 0.f : 0.39f);
                        float r = (1.1f + 1.3f * ring) * s * (0.6f + 0.4f * f);
                        copy->setScale(numScale);
                        copy->setColor(bloomColor);
                        copy->setOpacity(static_cast<GLubyte>(255.f * f * (k < 8 ? 0.32f : 0.18f)));
                        copy->setPosition({x0 + numX + std::cos(a) * r, y + std::sin(a) * r});
                    }
                    row.glowing = f > 0.f;
                }
            }
        }

        // a counted click was just played
        void onPassed(Result const& r) {
            int tier = windowTier(r);
            if (tier < 0) return;

            if (r.cbf && r.window <= 3 && settingBool("cbf-popup")) {
                m_cbfPopup->setString(fmt::format("({:.2f}) w/ CBF", r.cbfWidth).c_str());
                m_cbfPopup->setColor(tierTextColor(tier));
                m_cbfTime = 0.f;
            }

            if (!settingBool("click-markers") || !m_layer || !m_layer->m_objectLayer) return;
            if (r.window > static_cast<int>(settingInt("ring-max-window"))) return;
            if (auto* ring = RingMarker::create(tierRingColor(tier), ringLabel(r), settingBool("show-labels"))) {
                ring->setPosition({r.x, r.y});
                ring->setID("click-ring"_spr);
                m_layer->m_objectLayer->addChild(ring, 10001);
                m_rings.emplace_back(ring);
            }
        }

        void updateCbfPopup(float dt) {
            m_cbfTime += dt;
            constexpr float hold = 1.1f, fade = 0.5f;
            bool show = m_cbfTime < hold + fade && m_hudRoot->isVisible();
            m_cbfPopup->setVisible(show);
            if (!show) return;
            float s = hudScale();
            m_cbfPopup->setScale(0.42f * s);
            m_cbfPopup->setPosition({m_hudNumX + 52.f * s, m_hudTop - m_hudSpacing * 1.5f});
            float a = m_cbfTime < hold ? 1.f : 1.f - (m_cbfTime - hold) / fade;
            m_cbfPopup->setOpacity(static_cast<GLubyte>(255.f * std::clamp(a, 0.f, 1.f)));
        }

        // -------------------------------------------------------- rings

        void updateRings() {
            if (m_rings.empty() || !m_layer || !m_layer->m_player1) return;
            float px = m_layer->m_player1->getPositionX();
            std::erase_if(m_rings, [px](geode::Ref<CCNode> const& ring) {
                if (ring->getPositionX() > px - 900.f) return false;
                ring->removeFromParent();
                return true;
            });
        }

        void clearRings() {
            for (auto& ring : m_rings) {
                if (ring) ring->removeFromParent();
            }
            m_rings.clear();
        }

        // -------------------------------------------------------- bottom left: percent + raw precision

        void updateBottom(ResultSet const& set, bool counting) {
            bool show = settingBool("show-precision") && !counting && !set.results.empty() && m_layer;
            for (auto* lbl : {m_percentLabel, m_precisionLabel, m_precisionCbfLabel}) lbl->setVisible(show);
            if (!show) return;

            auto win = CCDirector::get()->getWinSize();
            float s = hudScale();
            float textScale = 0.44f * s;
            bool right = settingString("hud-position") == "Bottom Left";

            bool percentOn = !m_layer->m_isPlatformer && m_layer->m_levelLength > 0.f && m_layer->m_player1;
            m_percentLabel->setVisible(percentOn);
            if (percentOn) {
                float pct = std::clamp(m_layer->m_player1->getPositionX() / m_layer->m_levelLength * 100.f, 0.f, 100.f);
                if (m_layer->m_hasCompletedLevel || m_layer->m_levelEndAnimationStarted) pct = 100.f;
                m_percentLabel->setString(fmt::format("{:.2f}%", pct).c_str());
            }
            m_precisionLabel->setString(fmt::format("{:.2f}", m_precision).c_str());

            bool done = m_next >= set.results.size() && set.completed &&
                        (m_layer->m_hasCompletedLevel || m_layer->m_levelEndAnimationStarted);
            bool cbfDiffers = std::abs(m_precisionCbf - m_precision) > 0.005;
            m_precisionCbfLabel->setVisible(done && cbfDiffers);
            if (done && cbfDiffers) m_precisionCbfLabel->setString(fmt::format("({:.2f} w/ CBF)", m_precisionCbf).c_str());

            float line = 22.f * s;
            for (auto* lbl : {m_percentLabel, m_precisionLabel, m_precisionCbfLabel}) {
                lbl->setScale(textScale);
                lbl->setAnchorPoint({right ? 1.f : 0.f, 0.f});
            }
            float edge = right ? win.width - 5.f : 5.f;
            float dir = right ? -1.f : 1.f;
            if (right) {
                float cbfW = m_precisionCbfLabel->isVisible() ? m_precisionCbfLabel->getScaledContentSize().width + 8.f * s : 0.f;
                m_precisionCbfLabel->setPosition({edge, 4.f});
                m_precisionLabel->setPosition({edge - cbfW, 4.f});
            } else {
                m_precisionLabel->setPosition({edge, 4.f});
                m_precisionCbfLabel->setPosition({edge + dir * (m_precisionLabel->getScaledContentSize().width + 8.f * s), 4.f});
            }
            m_percentLabel->setPosition({edge, 4.f + line});
        }

        // -------------------------------------------------------- player path
        // a thin line along where the player has been (the wave draws its own trail)

        struct TrailPoint {
            CCPoint pos;
            bool gap = false; // don't connect this point to the one before
        };

        void feedTrail(std::deque<TrailPoint>& trail, PlayerObject* p) {
            if (!p || !p->getParent() || !p->isVisible()) return;
            auto world = p->getParent()->convertToWorldSpace(p->getPosition());
            auto pos = m_layer->m_objectLayer->convertToNodeSpace(world);
            bool skip = p->m_isDart || p->m_isDead;
            if (!trail.empty()) {
                auto const& last = trail.back();
                float d = ccpDistance(last.pos, pos);
                if (d < 1.5f && !skip) return;
                if (d > 90.f) skip = true; // teleport or respawn
            }
            trail.push_back({pos, skip || trail.empty()});
            while (trail.size() > 3000 || (!trail.empty() && trail.front().pos.x < pos.x - 700.f)) trail.pop_front();
        }

        void updatePath(bool counting) {
            auto& G = g();
            bool want = m_layer && m_layer->m_objectLayer && settingBool("show-path") && !counting &&
                        (G.playbackActive || !G.shown.results.empty());
            if (!want) {
                if (m_pathDraw) m_pathDraw->clear();
                m_trail.clear();
                m_trail2.clear();
                return;
            }
            if (!m_pathDraw) {
                m_pathDraw = makeDrawNode(kAlphaBlend);
                m_pathDraw->setID("player-path"_spr);
                m_layer->m_objectLayer->addChild(m_pathDraw, 9997);
            }
            this->feedTrail(m_trail, m_layer->m_player1);
            if (m_layer->m_gameState.m_isDualMode) this->feedTrail(m_trail2, m_layer->m_player2);
            else m_trail2.clear();

            m_pathDraw->clear();
            for (auto const* trail : {&m_trail, &m_trail2}) {
                size_t n = trail->size();
                for (size_t i = 1; i < n; i++) {
                    auto const& a = (*trail)[i - 1];
                    auto const& b = (*trail)[i];
                    if (b.gap) continue;
                    // solid (not see-through): GD draws segment ends square, overlapping
                    // see-through ends would show as brighter dots
                    float age = static_cast<float>(i) / static_cast<float>(n);
                    float v = 0.35f + 0.58f * age;
                    m_pathDraw->drawSegment(a.pos, b.pos, 0.55f, ccColor4F{v, v, v, 1.f});
                }
            }
        }

        // -------------------------------------------------------- trajectories

        void updateTrajectories(ResultSet const& set) {
            if (!m_layer || !m_layer->m_objectLayer) return;
            bool want = settingBool("show-projections") && !set.paths.empty() && set.paths.size() == set.results.size();
            if (!want) {
                if (m_trajDraw) m_trajDraw->clear();
                return;
            }
            if (!m_trajDraw) {
                m_trajDraw = makeDrawNode(kAlphaBlend);
                m_trajDraw->setID("trajectories"_spr);
                m_layer->m_objectLayer->addChild(m_trajDraw, 9998);
            }
            m_trajDraw->clear();
            if (!m_layer->m_player1) return;
            float px = m_layer->m_player1->getPositionX();
            int maxWindow = static_cast<int>(settingInt("ring-max-window"));

            for (size_t i = 0; i < set.results.size(); i++) {
                auto const& r = set.results[i];
                if (windowTier(r) < 0 || r.window > maxWindow) continue;
                if (r.x < px - 40.f || r.x > px + 520.f) continue;
                if (r.tick <= g().tick && r.x < px) continue; // already played
                auto const& rp = set.paths[i];
                ccColor4F ok{1.f, 0.9f, 0.15f, 1.f};
                ccColor4F bad{1.f, 0.3f, 0.3f, 1.f};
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
        // the full window of every counted click, drawn into the level itself

        void rebuildBands() {
            auto& G = g();
            G.markersDirty = false;
            if (m_bands) {
                m_bands->removeFromParent();
                m_bands = nullptr;
            }
            if (!m_layer || !m_layer->m_objectLayer || !settingBool("show-bands")) return;
            if (G.shown.results.empty()) return;

            m_bands = CCNode::create();
            m_bands->setID("bands"_spr);
            m_layer->m_objectLayer->addChild(m_bands, 9999);

            auto* draw = makeDrawNode(kAlphaBlend);
            m_bands->addChild(draw);

            int maxWindow = static_cast<int>(settingInt("ring-max-window"));
            bool labels = settingBool("show-labels");
            constexpr float halfH = 17.f;

            for (auto const& r : G.shown.results) {
                if (windowTier(r) < 0 || r.window > maxWindow) continue;
                auto col = windowColor(r);
                float x0 = std::min(r.xL, r.xR);
                float x1 = std::max(r.xL, r.xR);
                if (x1 - x0 < 2.f) {
                    float mid = (x0 + x1) / 2.f;
                    x0 = mid - 1.f;
                    x1 = mid + 1.f;
                }
                CCPoint verts[4] = {{x0, r.y - halfH}, {x1, r.y - halfH}, {x1, r.y + halfH}, {x0, r.y + halfH}};
                draw->drawPolygon(verts, 4, ccColor4F{col.r, col.g, col.b, 0.22f}, 0.6f, ccColor4F{col.r, col.g, col.b, 0.9f});
                draw->drawSegment({r.x, r.y - halfH - 5.f}, {r.x, r.y + halfH + 5.f}, 0.6f, ccColor4F{1.f, 1.f, 1.f, 0.85f});

                if (labels) {
                    auto* lbl = CCLabelBMFont::create(windowLabel(r).c_str(), "bigFont.fnt");
                    lbl->setScale(0.26f);
                    lbl->setColor(tierRingColor(windowTier(r)));
                    lbl->setPosition({(x0 + x1) / 2.f, r.y + halfH + 10.f});
                    m_bands->addChild(lbl);
                }
            }
        }

        PlayLayer* m_layer = nullptr;

        CCNode* m_hudRoot = nullptr;
        std::vector<HudRow> m_rows;
        std::string m_mode;
        bool m_frames = true;
        bool m_bandsOn = false;
        float m_hudX = 5.f, m_hudNumX = 60.f, m_hudTop = 0.f, m_hudSpacing = 22.f;

        CCLabelBMFont* m_cbfPopup = nullptr;
        float m_cbfTime = 99.f;

        CCLabelBMFont* m_percentLabel = nullptr;
        CCLabelBMFont* m_precisionLabel = nullptr;
        CCLabelBMFont* m_precisionCbfLabel = nullptr;
        double m_precision = 0.0;
        double m_precisionCbf = 0.0;

        CCLabelBMFont* m_progress = nullptr;
        CCLabelBMFont* m_recLabel = nullptr;
        float m_recTime = 0.f;
        CCNode* m_bands = nullptr;
        CCDrawNode* m_trajDraw = nullptr;
        CCDrawNode* m_pathDraw = nullptr;
        std::deque<TrailPoint> m_trail, m_trail2;
        std::vector<geode::Ref<CCNode>> m_rings;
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
