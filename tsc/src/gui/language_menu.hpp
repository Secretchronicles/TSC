// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "chinese_font.hpp"
#include "../core/string_format.hpp"
#include <CEGUI/widgets/ScrolledContainer.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <vector>

namespace TSC::LanguageMenu {

inline std::string Name(const std::string& code)
{
    // Show each name in its own language regardless of the interface language.
    static const std::map<std::string, std::string> names = {
        {"de", "Deutsch"}, {"el", "Ελληνικά"}, {"en", "English"},
        {"es", "Español"}, {"fi_FI", "Suomi"}, {"fr", "Français"},
        {"gl_ES", "Galego"}, {"hu", "Magyar"}, {"it", "Italiano"},
        {"nl", "Nederlands"}, {"nn", "Norsk nynorsk"}, {"pl", "Polski"},
        {"pt_BR", "Português (Brasil)"}, {"ru", "Русский"},
        {"tr", "Türkçe"}, {"zh_TW", "繁體中文"}
    };
    const auto name = names.find(code);
    return name == names.end() ? code : name->second;
}

inline std::string Resolve(std::string locale, const std::vector<std::string>& codes)
{
    locale = locale.substr(0, locale.find_first_of(".@"));
    std::replace(locale.begin(), locale.end(), '-', '_');
    if (locale == "fi")
        locale = "fi_FI";
    if (std::find(codes.begin(), codes.end(), locale) != codes.end())
        return locale;
    const auto base = locale.substr(0, locale.find('_'));
    return std::find(codes.begin(), codes.end(), base) != codes.end() ? base : "en";
}

inline void Reveal(CEGUI::Window& button)
{
    auto* pane = dynamic_cast<CEGUI::ScrollablePane*>(button.getParent()->getParent());
    if (!pane)
        return;
    auto* bar = pane->getVertScrollbar();
    const float top = button.getYPosition().d_offset;
    const float bottom = top + button.getPixelSize().d_height;
    if (top < bar->getScrollPosition())
        bar->setScrollPosition(top);
    else if (bottom > bar->getScrollPosition() + bar->getPageSize())
        bar->setScrollPosition(bottom - bar->getPageSize());
}

inline void Arrange(CEGUI::ScrollablePane& pane)
{
    const auto* content = pane.getContentPane();
    const size_t count = content->getChildCount();
    float width = 1, height = 28;
    for (size_t i = 0; i < count; ++i) {
        auto* button = content->getChildAtIdx(i);
        width = std::max(width, button->getFont()->getTextExtent(button->getText()) + 42);
        height = std::max(height, button->getFont()->getFontHeight() + 10);
    }
    const float available = std::max(1.0f, pane.getPixelSize().d_width - pane.getVertScrollbar()->getPixelSize().d_width - 2);
    const auto columns = std::max<size_t>(1, static_cast<size_t>(available / width));
    const float cell = std::floor(available / columns);
    for (size_t i = 0; i < count; ++i) {
        auto* button = content->getChildAtIdx(i);
        button->setPosition(CEGUI::UVector2(CEGUI::UDim(0, (i % columns) * cell), CEGUI::UDim(0, (i / columns) * height)));
        button->setSize(CEGUI::USize(CEGUI::UDim(0, cell), CEGUI::UDim(0, height)));
    }
}

inline void Populate(CEGUI::Window& page, std::vector<std::string> codes,
                     const std::string& system_locale, std::string& saved,
                     std::function<void()> changed)
{
    auto* summary = page.getChild("current_language");
    auto* pane = static_cast<CEGUI::ScrollablePane*>(page.getChild("languages"));
    pane->setContentPaneAutoSized(true);
    const auto automatic = Resolve(system_locale, codes);
    const auto selected = saved.empty() ? "" : Resolve(saved, codes);
    std::sort(codes.begin(), codes.end(), [](const auto& a, const auto& b) { return Name(a) < Name(b); });
    codes.insert(codes.begin(), "");
    for (const auto& code : codes) {
        const auto effective = code.empty() ? automatic : code;
        auto* chinese = effective == "zh_TW" ? Traditional_Chinese_Font() : nullptr;
        const auto name = effective == "zh_TW" && !chinese ? "Traditional Chinese" : Name(effective);
        const auto label = code.empty() ? std::string(_("default")) : name + " (" + code + ")";
        auto* button = static_cast<CEGUI::RadioButton*>(CEGUI::WindowManager::getSingleton().createWindow(
            "TSCLook256/RadioButton", "language_" + code));
        pane->addChild(button);
        button->setMouseInputPropagationEnabled(true);
        if (chinese && !code.empty())
            button->setFont(chinese);
        button->setText(reinterpret_cast<const CEGUI::utf8*>(label.c_str()));
        const auto update = [summary, chinese, name]() {
            const auto text = string_format(_("Currently selected language: %s"), name.c_str());
            summary->setFont(chinese ? chinese : CEGUI::System::getSingleton().getDefaultGUIContext().getDefaultFont());
            summary->setText(reinterpret_cast<const CEGUI::utf8*>(text.c_str()));
        };
        if (code == selected) {
            button->setSelected(true);
            update();
        }
        button->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged,
            [button, code, update, &saved, changed](const CEGUI::EventArgs&) {
                if (button->isSelected() && saved != code) {
                    saved = code;
                    changed();
                    update();
                }
                return true;
            });
    }
    pane->subscribeEvent(CEGUI::Window::EventSized, [pane](const CEGUI::EventArgs&) {
        Arrange(*pane);
        return true;
    });
    Arrange(*pane);
}

} // namespace TSC::LanguageMenu
