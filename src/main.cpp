#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/web.hpp>

using namespace geode::prelude;

namespace {
    constexpr char CLOUD_ENDPOINT[] = "https://auto-deco-cloud-ai.ariqazfar6767.workers.dev/v1/plan";

    void testCloudAI() {
        auto token = Mod::get()->getSettingValue<std::string>("cloud-token");
        if (token.empty()) {
            FLAlertLayer::create(
                "Auto Deco X",
                "Add your <cy>Cloud AI Token</c> in the mod settings first. Do not enter your OpenAI API key here.",
                "OK"
            )->show();
            return;
        }

        // A small, safe connectivity probe. The production level analyzer will
        // replace this sample with real geometry and candidate decoration anchors.
        matjson::Value payload = matjson::Value::object();
        payload["geometry"] = matjson::Value::object({
            {"kind", "connectivity_test"},
            {"game_version", "2.2091"},
            {"source", "auto-deco-x"}
        });

        matjson::Value anchors = matjson::Value::array();
        anchors.push(matjson::Value::object({
            {"id", "adx-test-anchor"},
            {"x", 0},
            {"y", 0},
            {"kind", "structure"}
        }));
        payload["anchors"] = anchors;

        web::WebRequest request;
        request.header("Content-Type", "application/json");
        request.header("Authorization", "Bearer " + token);
        request.userAgent("Auto-Deco-X/1.0.0");
        request.timeout(std::chrono::seconds(35));
        request.bodyJSON(payload);

        async::spawn(
            request.post(CLOUD_ENDPOINT),
            [](web::WebResponse response) {
                auto body = response.string().unwrapOr("The server returned an unreadable response.");
                if (response.code() >= 200 && response.code() < 300) {
                    log::info("[Auto Deco X] Cloud AI replied: {}", body);
                    FLAlertLayer::create(
                        "Cloud AI Connected",
                        "The Cloud AI endpoint replied successfully. Check the Geode log for the test plan.",
                        "Nice"
                    )->show();
                } else {
                    log::error("[Auto Deco X] Cloud AI HTTP {}: {}", response.code(), body);
                    FLAlertLayer::create(
                        "Cloud AI Error",
                        fmt::format("HTTP {}. Check your Cloud AI token and Worker configuration.", response.code()),
                        "OK"
                    )->show();
                }
            }
        );
    }
}

class $modify(AutoDecoXMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) {
            return false;
        }

        auto menu = CCMenu::create();
        menu->setID("auto-deco-x-menu");
        menu->setPosition({0.f, 0.f});

        auto button = CCMenuItemExt::createSpriteExtra(
            ButtonSprite::create("AUTO DECO X"),
            [](CCMenuItemSpriteExtra*) {
                createQuickPopup(
                    "Auto Deco X",
                    "GPT-powered Cloud AI is wired to your existing Worker.\n\nPress <cy>Test Cloud AI</c> to verify the connection.",
                    "Close",
                    "Test Cloud AI",
                    [](auto, bool accepted) {
                        if (accepted) {
                            testCloudAI();
                        }
                    }
                );
            }
        );
        button->setPosition({CCDirector::get()->getWinSize().width - 78.f, 34.f});
        menu->addChild(button);
        this->addChild(menu, 100);

        return true;
    }
};
