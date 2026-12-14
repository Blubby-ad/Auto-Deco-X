#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

using namespace geode::prelude;

namespace {
    constexpr char CLOUD_ENDPOINT[] = "https://auto-deco-cloud-ai.ariqazfar6767.workers.dev/v1/plan";
    constexpr size_t MAX_ANCHORS = 1800;
    constexpr size_t MAX_PLACEMENTS = 220;

    struct AnchorInfo {
        cocos2d::CCPoint position;
        float halfWidth = 15.f;
        float halfHeight = 15.f;
    };

    struct AnchorBuildResult {
        matjson::Value json = matjson::Value::array();
        std::unordered_map<std::string, AnchorInfo> lookup;
        size_t sourceObjectCount = 0;
    };

    AnchorBuildResult collectLevelAnchors(LevelEditorLayer* editor) {
        AnchorBuildResult result;
        if (!editor) {
            return result;
        }

        result.sourceObjectCount = editor->m_objectVector.size();

        size_t index = 0;
        for (auto* object : editor->m_objectVector) {
            if (!object || object->m_isDecoration) {
                continue;
            }

            // Triggers and editor-only helper objects are not useful geometry anchors.
            if (object->m_objectID <= 0 || object->m_objectID >= 1000) {
                continue;
            }

            if (result.lookup.size() >= MAX_ANCHORS) {
                break;
            }

            auto id = fmt::format("a{}", index++);
            auto position = object->getPosition();
            auto contentSize = object->getContentSize();
            auto width = std::max(12.f, contentSize.width * object->getScaleX());
            auto height = std::max(12.f, contentSize.height * object->getScaleY());

            result.lookup.emplace(id, AnchorInfo{
                position,
                width * 0.5f,
                height * 0.5f
            });

            result.json.push(matjson::makeObject({
                {"id", id},
                {"x", position.x},
                {"y", position.y},
                {"kind", "structure"},
                {"object_id", object->m_objectID},
                {"width", width},
                {"height", height},
                {"rotation", object->getRotation()},
                {"scale_x", object->getScaleX()},
                {"scale_y", object->getScaleY()}
            }));
        }

        return result;
    }

    cocos2d::CCPoint positionForPlacement(
        AnchorInfo const& anchor,
        std::string const& face
    ) {
        auto position = anchor.position;
        if (face == "top") {
            position.y += anchor.halfHeight + 5.f;
        } else if (face == "bottom") {
            position.y -= anchor.halfHeight + 5.f;
        } else if (face == "left") {
            position.x -= anchor.halfWidth + 5.f;
        } else if (face == "right") {
            position.x += anchor.halfWidth + 5.f;
        }
        return position;
    }

    size_t applyAIPlan(
        LevelEditorLayer* editor,
        matjson::Value const& responseJson,
        std::unordered_map<std::string, AnchorInfo> const& anchors
    ) {
        if (!editor || !responseJson.contains("plan")) {
            return 0;
        }

        auto placementsResult = responseJson["plan"]["placements"].asArray();
        if (!placementsResult) {
            return 0;
        }

        size_t applied = 0;
        for (auto const& placement : placementsResult.unwrap()) {
            if (applied >= MAX_PLACEMENTS) {
                break;
            }

            auto anchorID = placement["anchor_id"].asString().unwrapOrDefault();
            auto anchorIt = anchors.find(anchorID);
            if (anchorIt == anchors.end()) {
                continue;
            }

            auto face = placement["face"].asString().unwrapOr("inside");
            auto detail = placement["detail"].asString().unwrapOr("panel");
            auto intensity = placement["intensity"].as<double>().unwrapOr(0.5);
            intensity = std::clamp(intensity, 0.0, 1.0);

            auto position = positionForPlacement(anchorIt->second, face);

            // Build each AI detail from a small, non-colliding decoration block.
            auto* deco = editor->createObject(1, position, false);
            if (!deco) {
                continue;
            }

            float scaleX = 0.22f + static_cast<float>(intensity) * 0.25f;
            float scaleY = scaleX;
            float rotation = 0.f;
            unsigned char opacity = 220;

            if (detail == "edge_trim") {
                scaleX = 0.75f;
                scaleY = 0.11f + static_cast<float>(intensity) * 0.04f;
            } else if (detail == "support") {
                scaleX = 0.12f + static_cast<float>(intensity) * 0.04f;
                scaleY = 0.75f;
            } else if (detail == "panel") {
                scaleX = 0.48f + static_cast<float>(intensity) * 0.2f;
                scaleY = 0.32f + static_cast<float>(intensity) * 0.12f;
            } else if (detail == "inset") {
                scaleX = 0.42f;
                scaleY = 0.18f;
            } else if (detail == "brace") {
                scaleX = 0.62f;
                scaleY = 0.10f;
                rotation = 45.f;
            } else if (detail == "grille") {
                scaleX = 0.72f;
                scaleY = 0.075f;
            } else if (detail == "crack") {
                scaleX = 0.55f;
                scaleY = 0.065f;
                rotation = -32.f;
            } else if (detail == "shadow") {
                scaleX = 0.9f;
                scaleY = 0.22f;
                opacity = 90;
                position.y -= 3.f;
                deco->setPosition(position);
            }

            deco->m_isDecoration = true;
            deco->setScaleX(scaleX);
            deco->setScaleY(scaleY);
            deco->setRotation(rotation);
            deco->setOpacity(opacity);
            deco->setObjectColor(cocos2d::ccColor3B{205, 205, 205});
            ++applied;
        }

        return applied;
    }

    void requestAIDecoration(
        LevelEditorLayer* editor,
        std::string prompt,
        CCLabelBMFont* statusLabel
    ) {
        auto setStatus = [statusLabel](std::string const& text) {
            if (statusLabel) {
                statusLabel->setString(text.c_str());
            }
        };

        auto token = Mod::get()->getSettingValue<std::string>("cloud-token");
        if (token.empty()) {
            setStatus("Add your Cloud AI Token in Geode settings first.");
            return;
        }

        auto anchorData = collectLevelAnchors(editor);
        if (anchorData.lookup.empty()) {
            setStatus("No block structures found. Open a level with blocks in the editor.");
            return;
        }

        matjson::Value geometry = matjson::makeObject({
            {"kind", "geometry_dash_level"},
            {"game_version", "2.2091"},
            {"source", "auto-deco-x"},
            {"coordinate_space", "editor_world"},
            {"object_count", static_cast<int>(anchorData.sourceObjectCount)},
            {"anchor_count", static_cast<int>(anchorData.lookup.size())},
            {"prompt", prompt},
            {"constraints", "Follow the existing geometry and align every detail to nearby structures. Keep gameplay paths clear. Do not use spinning decorations, clouds, stars, music notes, or pulsing objects. Avoid random floating objects and avoid clutter."}
        });

        matjson::Value payload = matjson::Value::object();
        payload["geometry"] = geometry;
        payload["anchors"] = anchorData.json;
        // Top-level prompt is included for Workers that support direct prompt overrides.
        payload["prompt"] = prompt;

        web::WebRequest request;
        request.header("Content-Type", "application/json");
        request.header("Authorization", "Bearer " + token);
        request.userAgent("Auto-Deco-X/1.1.1");
        request.bodyJSON(payload);

        setStatus(fmt::format(
            "AI is planning from {} structure anchors...",
            anchorData.lookup.size()
        ));

        Ref<LevelEditorLayer> editorRef(editor);
        Ref<CCLabelBMFont> statusRef(statusLabel);
        auto anchorLookup = std::move(anchorData.lookup);

        async::spawn(
            request.post(CLOUD_ENDPOINT),
            [editorRef, statusRef, anchorLookup = std::move(anchorLookup)](web::WebResponse response) mutable {
                if (response.code() < 200 || response.code() >= 300) {
                    auto body = response.string().unwrapOr("No response body");
                    log::error("[Auto Deco X] Cloud AI HTTP {}: {}", response.code(), body);
                    if (statusRef) {
                        auto message = fmt::format("Cloud AI error: HTTP {}", response.code());
                        statusRef->setString(message.c_str());
                    }
                    return;
                }

                auto parsed = response.json();
                if (!parsed) {
                    if (statusRef) {
                        statusRef->setString("Cloud AI replied with invalid JSON.");
                    }
                    return;
                }

                auto const& responseJson = parsed.unwrap();
                auto applied = applyAIPlan(editorRef, responseJson, anchorLookup);

                auto summary = responseJson["plan"]["summary"].asString().unwrapOr("AI decoration pass finished.");
                if (summary.size() > 72) {
                    summary.resize(72);
                    summary += "...";
                }

                log::info("[Auto Deco X] Applied {} AI decorations. {}", applied, summary);
                if (statusRef) {
                    auto message = applied > 0
                        ? fmt::format("Applied {} AI details. {}", applied, summary)
                        : "AI returned no usable placements. Check Worker prompt support and the Geode log.";
                    statusRef->setString(message.c_str());
                }
            }
        );
    }

    class AutoDecoPromptPopup : public geode::Popup {
        Ref<LevelEditorLayer> m_editor;
        geode::TextInput* m_promptInput = nullptr;
        CCLabelBMFont* m_statusLabel = nullptr;

        void addPreset(
            CCMenu* menu,
            char const* label,
            std::string prompt,
            float x,
            float y
        ) {
            auto input = Ref<geode::TextInput>(m_promptInput);
            auto item = CCMenuItemExt::createSpriteExtra(
                ButtonSprite::create(label),
                [input, prompt = std::move(prompt)](CCMenuItemSpriteExtra*) {
                    if (input) {
                        input->setString(prompt);
                    }
                }
            );
            item->setScale(0.52f);
            item->setPosition({x, y});
            menu->addChild(item);
        }

    protected:
        bool init(LevelEditorLayer* editor) {
            if (!Popup::init(360.f, 260.f)) {
                return false;
            }

            m_editor = Ref<LevelEditorLayer>(editor);
            this->setTitle("AUTO DECO X");

            auto hint = CCLabelBMFont::create(
                "TYPE A PROMPT OR TAP A PRESET",
                "goldFont.fnt"
            );
            hint->setScale(0.34f);
            hint->setPosition({180.f, 202.f});
            m_mainLayer->addChild(hint);

            m_promptInput = geode::TextInput::createMultiline(
                cocos2d::CCSize{316.f, 66.f},
                "Describe the decoration you want..."
            );
            if (m_promptInput) {
                m_promptInput->setCommonFilter(geode::CommonFilter::TextEmojis);
                m_promptInput->setMaxCharCount(420);
                m_promptInput->setFontScale(0.55f);
                m_promptInput->setPlaceholderScale(0.48f);
                m_promptInput->setWrap(true);
                m_promptInput->setPosition({180.f, 151.f});
                m_mainLayer->addChild(m_promptInput);
            }

            auto presetLabel = CCLabelBMFont::create("QUICK PROMPTS", "goldFont.fnt");
            presetLabel->setScale(0.32f);
            presetLabel->setPosition({180.f, 106.f});
            m_mainLayer->addChild(presetLabel);

            auto presetMenu = CCMenu::create();
            presetMenu->setPosition({0.f, 0.f});
            m_mainLayer->addChild(presetMenu);

            addPreset(presetMenu, "CINEMATIC",
                "Cinematic dark-industrial decoration with layered edge trims, inset panels, braces and subtle shadows. Build clean depth around the existing structures.",
                62.f, 82.f);
            addPreset(presetMenu, "CYBER",
                "High-tech cyber structure with precise panels, thin neon-style trims, parallel grilles and reinforced supports. Keep everything aligned to the existing blocks.",
                180.f, 82.f);
            addPreset(presetMenu, "RUINS",
                "Ancient ruined stone architecture with chipped edges, broken seams, layered stone panels and restrained cracks. Keep the decoration grounded and readable.",
                298.f, 82.f);
            addPreset(presetMenu, "MECHANICAL",
                "Mechanical factory style with metal plates, braces, vents, narrow supports and industrial framing. Use structural repetition, not random filler.",
                62.f, 52.f);
            addPreset(presetMenu, "ORGANIC",
                "Organic cave architecture with layered rock edges, natural supports and carefully placed texture details. Follow the shape of the existing level.",
                180.f, 52.f);
            addPreset(presetMenu, "MINIMAL",
                "Minimal polished decoration using thin trims, selective panels and clean negative space. Keep the layout elegant and avoid clutter.",
                298.f, 52.f);

            m_statusLabel = CCLabelBMFont::create("Ready. Choose a preset or type a prompt.", "bigFont.fnt");
            m_statusLabel->setScale(0.30f);
            m_statusLabel->setPosition({180.f, 33.f});
            m_mainLayer->addChild(m_statusLabel);

            auto generate = CCMenuItemExt::createSpriteExtra(
                ButtonSprite::create("GENERATE DECORATION"),
                [this](CCMenuItemSpriteExtra*) {
                    if (!m_promptInput || !m_editor) {
                        return;
                    }
                    auto prompt = m_promptInput->getString();
                    if (prompt.empty()) {
                        m_statusLabel->setString("Pick a prompt or type one first.");
                        return;
                    }
                    requestAIDecoration(m_editor, prompt, m_statusLabel);
                }
            );
            generate->setScale(0.62f);
            generate->setPosition({180.f, 12.f});
            auto generateMenu = CCMenu::create();
            generateMenu->setPosition({0.f, 0.f});
            generateMenu->addChild(generate);
            m_mainLayer->addChild(generateMenu);

            return true;
        }

    public:
        static AutoDecoPromptPopup* create(LevelEditorLayer* editor) {
            auto ret = new AutoDecoPromptPopup();
            if (ret->init(editor)) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }
    };
}

class $modify(AutoDecoXMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) {
            return false;
        }

        auto menu = CCMenu::create();
        menu->setID("auto-deco-x-menu");
        menu->setPosition({0.f, 0.f});

        auto icon = CCSprite::create("auto-deco-icon.png"_spr);
        CCNode* buttonVisual = icon;
        if (icon) {
            icon->setScale(0.34f);
        } else {
            buttonVisual = ButtonSprite::create("AUTO DECO X");
            buttonVisual->setScale(0.7f);
        }

        auto button = CCMenuItemExt::createSpriteExtra(
            buttonVisual,
            [](CCMenuItemSpriteExtra*) {
                FLAlertLayer::create(
                    "Auto Deco X",
                    "Open a level in the editor and tap <cy>AI DECO</c>. Type your own decoration prompt or select a preset, then generate.",
                    "OK"
                )->show();
            }
        );
        button->setID("auto-deco-x-main-menu-button");
        button->setPosition({
            CCDirector::sharedDirector()->getWinSize().width - 42.f,
            38.f
        });
        menu->addChild(button);
        this->addChild(menu, 100);

        return true;
    }
};

class $modify(AutoDecoXEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) {
            return false;
        }

        auto menu = CCMenu::create();
        menu->setID("auto-deco-x-editor-menu");
        menu->setPosition({0.f, 0.f});

        auto button = CCMenuItemExt::createSpriteExtra(
            ButtonSprite::create("AI DECO"),
            [editorLayer](CCMenuItemSpriteExtra*) {
                if (!editorLayer) {
                    return;
                }
                auto popup = AutoDecoPromptPopup::create(editorLayer);
                if (popup) {
                    popup->show();
                }
            }
        );
        button->setScale(0.68f);

        auto winSize = CCDirector::sharedDirector()->getWinSize();
        button->setPosition({winSize.width - 48.f, winSize.height * 0.58f});
        menu->addChild(button);
        this->addChild(menu, 10000);

        return true;
    }
};
