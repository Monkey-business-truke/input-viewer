#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <deque>
#include <string>
#include <unordered_set>

using namespace geode::prelude;

class InputViewerOverlay;

namespace {
    using Clock = std::chrono::steady_clock;
    InputViewerOverlay* g_overlay = nullptr;

    struct ThemePalette {
        ccColor3B background;
        ccColor3B border;
        ccColor3B foreground;
    };

    ThemePalette getThemePalette(std::string const& name) {
        if (name == "Strawberry") {
            return {
                ccc3(42, 10, 22),
                ccc3(242, 91, 132),
                ccc3(255, 224, 235)
            };
        }
        if (name == "Navy Blue") {
            return {
                ccc3(8, 23, 46),
                ccc3(83, 151, 235),
                ccc3(221, 237, 255)
            };
        }
        if (name == "Light Mode") {
            return {
                ccc3(244, 246, 249),
                ccc3(49, 63, 82),
                ccc3(18, 27, 42)
            };
        }
        if (name == "Forest Green") {
            return {
                ccc3(11, 31, 20),
                ccc3(91, 181, 123),
                ccc3(225, 247, 231)
            };
        }

        // Pitch Black is the default theme.
        return {
            ccc3(5, 7, 10),
            ccc3(113, 127, 145),
            ccc3(237, 243, 250)
        };
    }

}

class InputViewerOverlay : public CCNode {
private:
    // UHD PNG sprites provide a soft alpha edge, avoiding the jagged edges
    // produced by drawing the squircle as a hard-edged polygon.
    CCSprite* m_border = nullptr;
    CCSprite* m_fill = nullptr;
    CCLabelTTF* m_arrow = nullptr;
    CCLabelTTF* m_totalCount = nullptr;
    CCLabelTTF* m_cps = nullptr;

    std::deque<Clock::time_point> m_pressTimes;
    std::unordered_set<int> m_heldInputs;
    std::uint64_t m_totalPresses = 0;

    float m_appliedScale = -1.f;
    std::string m_appliedTheme;
    std::string m_appliedShape;
    bool m_appliedActive = false;
    bool m_hasAppliedAppearance = false;

    CCSprite* createShapeSprite(bool border, std::string const& shape) {
        if (shape == "Circle") {
            return border
                ? CCSprite::create("keycap-border-circle.png"_spr)
                : CCSprite::create("keycap-fill-circle.png"_spr);
        }
        if (shape == "Square") {
            return border
                ? CCSprite::create("keycap-border-square.png"_spr)
                : CCSprite::create("keycap-fill-square.png"_spr);
        }
        if (shape == "Rounded Square") {
            return border
                ? CCSprite::create("keycap-border-rounded-square.png"_spr)
                : CCSprite::create("keycap-fill-rounded-square.png"_spr);
        }
        // Squircle uses the original antialiased assets.
        return border
            ? CCSprite::create("keycap-border.png"_spr)
            : CCSprite::create("keycap-fill.png"_spr);
    }

    void applyShape(std::string const& shape) {
        if (shape == m_appliedShape && m_border && m_fill) {
            return;
        }

        auto* newBorder = createShapeSprite(true, shape);
        auto* newFill = createShapeSprite(false, shape);
        if (!newBorder || !newFill) {
            log::error("Input Viewer: failed to load keycap shape assets");
            return;
        }

        newBorder->setPosition({26.f, 52.f});
        newFill->setPosition({26.f, 52.f});
        if (m_border) {
            m_border->removeFromParentAndCleanup(true);
        }
        if (m_fill) {
            m_fill->removeFromParentAndCleanup(true);
        }
        m_border = newBorder;
        m_fill = newFill;
        this->addChild(m_border, 0);
        this->addChild(m_fill, 1);
        m_appliedShape = shape;
    }

    void refreshAppearance() {
        const bool active = !m_heldInputs.empty();
        const std::string themeName =
            Mod::get()->getSettingValue<std::string>("theme");
        const std::string shapeName =
            Mod::get()->getSettingValue<std::string>("shape");

        const bool shapeChanged = shapeName != m_appliedShape;
        applyShape(shapeName);
        if (
            m_hasAppliedAppearance &&
            !shapeChanged &&
            themeName == m_appliedTheme &&
            active == m_appliedActive
        ) {
            return;
        }

        const ThemePalette palette = getThemePalette(themeName);

        // Pressing inverts the keycap's fill and foreground colours.
        const ccColor3B outerColor = active
            ? palette.background
            : palette.border;
        const ccColor3B fillColor = active
            ? palette.foreground
            : palette.background;
        const ccColor3B glyphColor = active
            ? palette.background
            : palette.foreground;

        if (m_border) {
            m_border->setColor(outerColor);
            m_border->setOpacity(255);
        }

        if (m_fill) {
            m_fill->setColor(fillColor);
            m_fill->setOpacity(255);
        }

        if (m_arrow) {
            m_arrow->setColor(glyphColor);
            m_arrow->setOpacity(255);
        }
        if (m_totalCount) {
            m_totalCount->setColor(glyphColor);
            m_totalCount->setOpacity(255);
        }
        if (m_cps) {
            m_cps->setColor(palette.foreground);
            m_cps->setOpacity(220);
        }

        m_appliedTheme = themeName;
        m_appliedShape = shapeName;
        m_appliedActive = active;
        m_hasAppliedAppearance = true;
    }

    void updateSettingsAndPosition() {
        const auto winSize = CCDirector::get()->getWinSize();
        const double xPercent = Mod::get()->getSettingValue<double>("position-x");
        const double yPercent = Mod::get()->getSettingValue<double>("position-y");
        const float scale = static_cast<float>(
            Mod::get()->getSettingValue<double>("ui-scale")
        );
        const bool showCps = Mod::get()->getSettingValue<bool>("show-cps");

        if (scale != m_appliedScale) {
            this->setScale(scale);
            m_appliedScale = scale;
        }

        if (m_cps && m_cps->isVisible() != showCps) {
            m_cps->setVisible(showCps);
        }

        const auto content = this->getContentSize();
        const float maxX = std::max(0.f, winSize.width - content.width * scale);
        const float maxY = std::max(0.f, winSize.height - content.height * scale);

        this->setPosition({
            maxX * static_cast<float>(xPercent / 100.0),
            maxY * static_cast<float>(yPercent / 100.0)
        });
    }

public:
    static InputViewerOverlay* create() {
        auto* ret = new InputViewerOverlay();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool init() override {
        if (!CCNode::init()) {
            return false;
        }

        // Widget footprint includes the optional CPS label below the keycap.
        this->setContentSize({ 52.f, 78.f });
        this->setAnchorPoint({ 0.f, 0.f });
        this->ignoreAnchorPointForPosition(false);

        // These are UHD sprites with transparent antialiased squircle edges.
        // Geode generates HD/SD variants from the source PNGs during the build.
        m_border = CCSprite::create("keycap-border.png"_spr);
        if (!m_border) {
            log::error("Input Viewer: failed to load keycap-border.png");
            return false;
        }
        m_border->setPosition({ 26.f, 52.f });
        this->addChild(m_border, 0);

        m_fill = CCSprite::create("keycap-fill.png"_spr);
        if (!m_fill) {
            log::error("Input Viewer: failed to load keycap-fill.png");
            return false;
        }
        m_fill->setPosition({ 26.f, 52.f });
        this->addChild(m_fill, 1);

        // Explicit UTF-8 bytes avoid Windows source-file encoding issues.
        m_arrow = CCLabelTTF::create("\xE2\x86\x91", "Segoe UI Symbol", 23.f);
        if (!m_arrow) {
            return false;
        }
        m_arrow->setPosition({ 26.f, 58.f });
        this->addChild(m_arrow, 2);

        m_totalCount = CCLabelTTF::create("0", "Arial", 11.f);
        if (!m_totalCount) {
            return false;
        }
        m_totalCount->setPosition({ 26.f, 40.f });
        this->addChild(m_totalCount, 2);

        m_cps = CCLabelTTF::create("0 CPS", "Arial", 10.f);
        if (!m_cps) {
            return false;
        }
        m_cps->setPosition({ 26.f, 11.f });
        this->addChild(m_cps, 2);

        this->scheduleUpdate();
        this->updateSettingsAndPosition();
        this->refreshAppearance();
        return true;
    }

    void registerInput(int source, bool down) {
        if (down) {
            // Count every press event delivered by Geometry Dash. The held-input
            // set is only for the pressed visual state; using its insert result
            // to gate counting can discard valid rapid presses above high CPS.
            m_heldInputs.insert(source);
            ++m_totalPresses;
            m_pressTimes.push_back(Clock::now());

            if (m_totalCount) {
                m_totalCount->setString(
                    std::to_string(m_totalPresses).c_str()
                );
            }
        }
        else {
            m_heldInputs.erase(source);
        }

        refreshAppearance();
    }

    void resetStats() {
        m_pressTimes.clear();
        m_heldInputs.clear();
        m_totalPresses = 0;

        if (m_totalCount) {
            m_totalCount->setString("0");
        }
        if (m_cps) {
            m_cps->setString("0 CPS");
        }

        refreshAppearance();
    }

    void update(float) override {
        const auto now = Clock::now();

        while (
            !m_pressTimes.empty() &&
            now - m_pressTimes.front() >= std::chrono::seconds(1)
        ) {
            m_pressTimes.pop_front();
        }

        if (m_cps) {
            const auto cpsText = std::to_string(m_pressTimes.size()) + " CPS";
            m_cps->setString(cpsText.c_str());
        }

        updateSettingsAndPosition();
        refreshAppearance();
    }
};

// Attach the overlay to gameplay and reset per-attempt statistics.
class $modify(InputViewerPlayLayer, PlayLayer) {
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();

        if (g_overlay) {
            return;
        }

        auto* overlay = InputViewerOverlay::create();
        if (!overlay) {
            log::error("Input Viewer: failed to create overlay");
            return;
        }

        overlay->setZOrder(9999);

        if (m_uiLayer) {
            m_uiLayer->addChild(overlay, 9999);
        }
        else {
            this->addChild(overlay, 9999);
        }

        g_overlay = overlay;
    }

    void resetLevel() {
        if (g_overlay) {
            g_overlay->resetStats();
        }
        PlayLayer::resetLevel();
    }

    void onQuit() {
        g_overlay = nullptr;
        PlayLayer::onQuit();
    }
};

// Count gameplay jump inputs from every supported input device.
// handleButton is the common gameplay path after the game maps device input
// to a jump action. Keep the two player states separate for dual-player levels.
class $modify(InputViewerBaseLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        if (button == 1 && g_overlay) {
            const int source = isPlayer1 ? 1 : 2;
            g_overlay->registerInput(source, down);
        }

        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};


// Provide settings access only from the in-level pause menu.
class $modify(InputViewerPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto winSize = CCDirector::get()->getWinSize();
        auto menu = CCMenu::create();
        if (!menu) {
            return;
        }
        // Use the same bottom-right placement as the main-menu entry.
        menu->setPosition({ 0.f, 0.f });
        menu->setID("input-viewer-pause-menu");

        auto sprite = ButtonSprite::create(
            "Input Viewer", "goldFont.fnt", "GJ_button_05.png", 0.55f
        );
        if (!sprite) {
            return;
        }
        sprite->setScale(0.7f);

        auto button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(InputViewerPauseLayer::onInputViewerSettings)
        );
        if (!button) {
            return;
        }
        button->setID("input-viewer-pause-settings-button");
        button->setPosition({winSize.width - 105.f, 42.f});
        menu->addChild(button);
        this->addChild(menu, 100);
    }

    void onInputViewerSettings(CCObject*) {
        geode::openSettingsPopup(Mod::get());
    }
};
