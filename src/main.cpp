#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/utils/Keyboard.hpp>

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

    struct PendingPhysicalInput {
        int source;
        bool down;
        Clock::time_point time;
    };

    InputViewerOverlay* g_overlay = nullptr;
    std::deque<PendingPhysicalInput> g_pendingInputs;

    void rememberPhysicalInput(int source, bool down) {
        const auto now = Clock::now();

        // Discard stale events so an unrelated key press cannot be matched
        // to a later gameplay input.
        while (!g_pendingInputs.empty() &&
               now - g_pendingInputs.front().time > std::chrono::milliseconds(200)) {
            g_pendingInputs.pop_front();
        }

        if (g_pendingInputs.size() >= 64) {
            g_pendingInputs.pop_front();
        }

        g_pendingInputs.push_back({ source, down, now });
    }

    bool takeRecentPhysicalInput(bool down, int& source) {
        const auto now = Clock::now();

        while (!g_pendingInputs.empty() &&
               now - g_pendingInputs.front().time > std::chrono::milliseconds(200)) {
            g_pendingInputs.pop_front();
        }

        // Use the newest recent physical event with the matching press/release
        // state. Keyboard controller events are filtered before entering this queue.
        auto match = g_pendingInputs.end();
        for (auto it = g_pendingInputs.begin(); it != g_pendingInputs.end(); ++it) {
            if (it->down == down &&
                now - it->time <= std::chrono::milliseconds(150)) {
                match = it;
            }
        }

        if (match == g_pendingInputs.end()) {
            return false;
        }

        source = match->source;
        g_pendingInputs.erase(match);
        return true;
    }
}

class InputViewerOverlay : public CCNode {
private:
    CCLayerColor* m_border = nullptr;
    CCLayerColor* m_fill = nullptr;
    CCLabelTTF* m_arrow = nullptr;
    CCLabelTTF* m_totalCount = nullptr;
    CCLabelTTF* m_cps = nullptr;

    std::deque<Clock::time_point> m_pressTimes;
    std::unordered_set<int> m_heldInputs;
    std::uint64_t m_totalPresses = 0;
    float m_appliedScale = -1.f;

    void refreshAppearance() {
        const bool active = !m_heldInputs.empty();

        if (m_border) {
            m_border->setColor(active ? ccc3(135, 238, 255) : ccc3(210, 232, 240));
            m_border->setOpacity(active ? 255 : 120);
        }

        if (m_fill) {
            m_fill->setColor(active ? ccc3(18, 57, 72) : ccc3(13, 18, 27));
            m_fill->setOpacity(active ? 245 : 225);
        }

        if (m_arrow) {
            m_arrow->setOpacity(active ? 255 : 155);
        }

        if (m_totalCount) {
            m_totalCount->setOpacity(active ? 255 : 190);
        }
    }

    void updateSettingsAndPosition() {
        const auto winSize = CCDirector::get()->getWinSize();
        const double xPercent = Mod::get()->getSettingValue<double>("position-x");
        const double yPercent = Mod::get()->getSettingValue<double>("position-y");
        const float scale = static_cast<float>(
            Mod::get()->getSettingValue<double>("ui-scale")
        );
        const bool showCps = Mod::get()->getSettingValue<bool>("show-cps");

        // Scale the root node so the keycap, arrow, total count, and CPS label
        // all retain their proportions.
        if (scale != m_appliedScale) {
            this->setScale(scale);
            m_appliedScale = scale;
        }

        if (m_cps && m_cps->isVisible() != showCps) {
            m_cps->setVisible(showCps);
        }

        // Percentages describe the bottom-left corner of the scaled widget.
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

        // Overall footprint: keycap plus the CPS label below it.
        this->setContentSize({ 40.f, 72.f });
        this->setAnchorPoint({ 0.f, 0.f });
        this->ignoreAnchorPointForPosition(false);

        // Two nested rectangles create a crisp, compact keycap.
        m_border = CCLayerColor::create(ccc4(210, 240, 255, 255), 38.f, 46.f);
        if (!m_border) {
            return false;
        }
        m_border->setPosition({ 1.f, 20.f });
        this->addChild(m_border, 0);

        m_fill = CCLayerColor::create(ccc4(13, 18, 27, 225), 34.f, 42.f);
        if (!m_fill) {
            return false;
        }
        m_fill->setPosition({ 3.f, 22.f });
        this->addChild(m_fill, 1);

        // Use explicit UTF-8 bytes so the arrow survives Windows editor encodings.
        m_arrow = CCLabelTTF::create("\xE2\x86\x91", "Segoe UI Symbol", 23.f);
        if (!m_arrow) {
            return false;
        }
        m_arrow->setColor(ccc3(238, 250, 255));
        m_arrow->setPosition({ 20.f, 51.f });
        this->addChild(m_arrow, 2);

        m_totalCount = CCLabelTTF::create("0", "Arial", 11.f);
        if (!m_totalCount) {
            return false;
        }
        m_totalCount->setColor(ccc3(238, 250, 255));
        m_totalCount->setPosition({ 20.f, 32.f });
        this->addChild(m_totalCount, 2);

        m_cps = CCLabelTTF::create("0 CPS", "Arial", 11.f);
        if (!m_cps) {
            return false;
        }
        m_cps->setColor(ccc3(235, 245, 250));
        m_cps->setOpacity(215);
        m_cps->setPosition({ 20.f, 8.f });
        this->addChild(m_cps, 2);

        this->scheduleUpdate();
        this->updateSettingsAndPosition();
        this->refreshAppearance();
        return true;
    }

    void registerInput(int source, bool down) {
        if (down) {
            const auto result = m_heldInputs.insert(source);
            if (result.second) {
                ++m_totalPresses;
                m_pressTimes.push_back(Clock::now());
                m_totalCount->setString(std::to_string(m_totalPresses).c_str());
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

        while (!m_pressTimes.empty() &&
               now - m_pressTimes.front() >= std::chrono::seconds(1)) {
            m_pressTimes.pop_front();
        }

        if (m_cps) {
            const auto cpsText = std::to_string(m_pressTimes.size()) + " CPS";
            m_cps->setString(cpsText.c_str());
        }

        // Read the saved Geode settings continuously so changes apply immediately.
        updateSettingsAndPosition();
    }
};

// --------------------------------------------------
// Collect real keyboard and mouse events.
// On Windows, controller-generated keyboard events have an empty native field.
// --------------------------------------------------

$execute {
    auto keyboardListener = KeyboardInputEvent().listen(
        [](cocos2d::enumKeyCodes key, KeyboardInputData& data) {
            if (data.action == KeyboardInputData::Action::Repeat) {
                return ListenerResult::Propagate;
            }

            const bool isPhysicalKeyboard =
                data.native.code != 0 || data.native.extra != 0;

            if (!isPhysicalKeyboard) {
                return ListenerResult::Propagate;
            }

            rememberPhysicalInput(
                static_cast<int>(key),
                data.action == KeyboardInputData::Action::Press
            );

            return ListenerResult::Propagate;
        }
    );
    keyboardListener.leak();

    auto mouseListener = MouseInputEvent().listen(
        [](MouseInputData& data) {
            // GD's normal mouse jump input is the left mouse button.
            if (data.button != MouseInputData::Button::Left) {
                return ListenerResult::Propagate;
            }

            rememberPhysicalInput(
                -1,
                data.action == MouseInputData::Action::Press
            );

            return ListenerResult::Propagate;
        }
    );
    mouseListener.leak();
}

// --------------------------------------------------
// Attach the overlay to gameplay and reset per-attempt statistics.
// --------------------------------------------------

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
        g_pendingInputs.clear();
        PlayLayer::resetLevel();
    }

    void onQuit() {
        g_overlay = nullptr;
        g_pendingInputs.clear();
        PlayLayer::onQuit();
    }
};

// --------------------------------------------------
// Only count gameplay jump presses that match a recent physical event.
// --------------------------------------------------

class $modify(InputViewerBaseLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        if (button == 1 && isPlayer1 && g_overlay) {
            int source = 0;
            if (takeRecentPhysicalInput(down, source)) {
                g_overlay->registerInput(source, down);
            }
        }

        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};
