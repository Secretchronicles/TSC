#include "network_window.hpp"

#include "../core/global_basic.hpp"
#include "../core/global_game.hpp"
#include "../core/game_core.hpp"
#include "../core/property_helper.hpp"
#include "../core/i18n.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/sprite_manager.hpp"
#include "../input/mouse.hpp"
#include "../input/replay.hpp"
#include "../level/level.hpp"
#include "../level/level_player.hpp"
#include "../network/session.hpp"
#include "../video/gl_surface.hpp"
#include "../video/renderer.hpp"

#include <CEGUI/CEGUI.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <sstream>
#include <utility>
#include <vector>

namespace TSC {
namespace {

using Clock = std::chrono::steady_clock;

struct Windows {
    std::unique_ptr<Network::Session> session;
    CEGUI::FrameWindow* setup = nullptr;
    CEGUI::FrameWindow* chat = nullptr;
    CEGUI::Editbox* port = nullptr;
    CEGUI::Editbox* newly_focused_port = nullptr;
    CEGUI::Editbox* address = nullptr;
    CEGUI::Editbox* remote_port = nullptr;
    CEGUI::Editbox* peer_id = nullptr;
    CEGUI::Editbox* target = nullptr;
    CEGUI::Editbox* message = nullptr;
    CEGUI::MultiLineEditbox* roster = nullptr;
    CEGUI::MultiLineEditbox* transcript = nullptr;
    CEGUI::Window* status = nullptr;
    Clock::time_point next_publish{};
    const Level* level = nullptr;
    std::string level_hash;
    std::array<unsigned int, Network::max_peers> colour_owners{};
    std::string log;
    std::vector<std::pair<CEGUI::Window*, const char*>> captions;
};

Windows windows;

std::string Text(CEGUI::Window* window)
{
    return reinterpret_cast<const char*>(window->getText().c_str());
}

void Set_Text(CEGUI::Window* window, const std::string& value)
{
    const CEGUI::String text(reinterpret_cast<const CEGUI::utf8*>(value.c_str()));
    if (window->getText() != text)
        window->setText(text);
}

CEGUI::Window* Child(CEGUI::Window* parent, const char* type, const char* name,
                     float x, float y, float width, float height)
{
    auto* window = CEGUI::WindowManager::getSingleton().createWindow(type, name);
    parent->addChild(window);
    window->setArea(CEGUI::URect(CEGUI::UDim(x, 0), CEGUI::UDim(y, 0),
        CEGUI::UDim(x + width, 0), CEGUI::UDim(y + height, 0)));
    window->setTextParsingEnabled(false);
    return window;
}

void Show(CEGUI::FrameWindow* frame)
{
    // These dialogs survive language changes. Preserve chat and input fields.
    for (const auto& [widget, key] : windows.captions)
        Set_Text(widget, _(key));
    frame->show();
    frame->activate();
    pMouseCursor->Set_Active(true);
}

CEGUI::FrameWindow* Frame(const char* name, const char* title,
                         float x, float y, float width, float height)
{
    auto& context = CEGUI::System::getSingleton().getDefaultGUIContext();
    auto* frame = static_cast<CEGUI::FrameWindow*>(Child(context.getRootWindow(), "TSCLook256/FrameWindow",
        name, x, y, width, height));
    windows.captions.emplace_back(frame, title);
    frame->setAlwaysOnTop(true);
    frame->setRollupEnabled(true);
    frame->subscribeEvent(CEGUI::FrameWindow::EventCloseClicked, [frame](const CEGUI::EventArgs&) {
        frame->hide();
        frame->deactivate();
        return true;
    });
    frame->hide();
    return frame;
}

CEGUI::Editbox* Entry(CEGUI::Window* parent, const char* name, const char* value,
                      float x, float y, float width, float height, unsigned int max)
{
    auto* entry = static_cast<CEGUI::Editbox*>(Child(parent, "TSCLook256/Editbox", name, x, y, width, height));
    entry->setMaxTextLength(max);
    Set_Text(entry, value);
    return entry;
}

CEGUI::Editbox* Port_Entry(CEGUI::Window* parent, const char* name, float x, float y, float width)
{
    auto* entry = Entry(parent, name, "42476", x, y, width, 0.08f, 5);
    // The default fills all five places. Select it on the first click,
    // after CEGUI has positioned the caret, but preserve drag selections.
    entry->subscribeEvent(CEGUI::Window::EventActivated, [entry](const CEGUI::EventArgs&) {
        windows.newly_focused_port = entry;
        return false;
    });
    entry->subscribeEvent(CEGUI::Window::EventMouseButtonUp, [entry](const CEGUI::EventArgs& event) {
        if (static_cast<const CEGUI::MouseEventArgs&>(event).button == CEGUI::LeftButton &&
            windows.newly_focused_port == entry) {
            windows.newly_focused_port = nullptr;
            if (!entry->getSelectionLength()) {
                entry->setCaretIndex(entry->getText().length());
                entry->setSelection(0, entry->getText().length());
            }
        }
        return false;
    });
    return entry;
}

template<class Callback>
void Button(CEGUI::Window* parent, const char* name, const char* label, Callback callback,
            float x, float y, float width, float height)
{
    auto* button = Child(parent, "TSCLook256/Button", name, x, y, width, height);
    // PushButton needs a down event for every press, even on a double click.
    button->setWantsMultiClickEvents(false);
    windows.captions.emplace_back(button, label);
    button->subscribeEvent(CEGUI::PushButton::EventClicked, [callback](const CEGUI::EventArgs&) {
        try {
            callback();
        }
        catch (const std::exception& error) {
            Set_Text(windows.status, error.what());
        }
        return true;
    });
}

unsigned int Number(const std::string& text, unsigned int max)
{
    unsigned int value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc() || result.ptr != text.data() + text.size() || value == 0 || value > max)
        throw std::invalid_argument(_("Enter a valid number"));
    return value;
}

void Add_Chat(const std::string& line)
{
    windows.log += line + "\n";
    while (windows.log.size() > 16000)
        windows.log.erase(0, windows.log.find('\n') + 1);
    if (windows.transcript) {
        Set_Text(windows.transcript, windows.log);
        windows.transcript->setCaretIndex(windows.transcript->getText().length());
    }
}

void Require_Session()
{
    if (!windows.session)
        throw std::runtime_error(_("Enable multiplayer first"));
}

void Send_Chat()
{
    Require_Session();
    const auto message = Text(windows.message);
    const auto destination = Text(windows.target);
    std::vector<unsigned int> targets;
    if (!destination.empty()) {
        std::istringstream input(destination);
        for (std::string id; input >> id;)
            targets.push_back(Number(id, 0xffffffffu));
        std::sort(targets.begin(), targets.end());
        targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
    }
    const auto peers = windows.session->Peers();
    const auto ready = [&](unsigned int id) {
        return std::any_of(peers.begin(), peers.end(), [id](const Network::Peer& peer) {
            return peer.ready && (!id || peer.id == id);
        });
    };
    if (targets.empty())
        targets.push_back(0);
    if (!std::all_of(targets.begin(), targets.end(), ready))
        throw std::runtime_error(_("The selected players must be connected and approved"));
    for (auto id : targets)
        windows.session->Send_Chat(id, message);
    Add_Chat(std::string(_("You")) + (targets.front() == 0 ? "" : " → " + destination) + ": " + message);
    windows.message->setText("");
}

void Create_Chat()
{
    auto* chat = Frame("network_chat", N_("Multiplayer chat"), 0.02f, 0.06f, 0.62f, 0.48f);
    windows.chat = chat;
    chat->setAlpha(0.75f);
    windows.transcript = static_cast<CEGUI::MultiLineEditbox*>(Child(chat, "TSCLook256/MultiLineEditbox",
        "transcript", 0.02f, 0.03f, 0.96f, 0.60f));
    windows.transcript->setReadOnly(true);
    windows.transcript->setWordWrapping(true);
    Set_Text(windows.transcript, windows.log);
    // Give translated recipient instructions their own row above the message.
    windows.captions.emplace_back(Child(chat, "TSCLook256/Label", "target_label", 0.02f, 0.65f, 0.60f, 0.15f),
        N_("IDs (blank: all)"));
    windows.target = Entry(chat, "target", "", 0.63f, 0.65f, 0.35f, 0.15f, 40);
    windows.message = Entry(chat, "message", "", 0.02f, 0.82f, 0.75f, 0.15f, 384);
    Button(chat, "send", N_("Send"), [] {
        try { Send_Chat(); }
        catch (const std::exception& error) { Add_Chat(error.what()); }
        windows.message->activate();
    }, 0.78f, 0.82f, 0.20f, 0.15f);
    windows.message->subscribeEvent(CEGUI::Editbox::EventTextAccepted, [](const CEGUI::EventArgs&) {
        try { Send_Chat(); }
        catch (const std::exception& error) { Add_Chat(error.what()); }
        return true;
    });
}

void Create_Setup()
{
    auto* setup = Frame("network_setup", N_("Network multiplayer"), 0.15f, 0.10f, 0.70f, 0.78f);
    windows.setup = setup;
    windows.captions.emplace_back(Child(setup, "TSCLook256/Label", "listen_label", 0.02f, 0.02f, 0.25f, 0.08f), N_("Listening port"));
    windows.port = Port_Entry(setup, "port", 0.28f, 0.02f, 0.15f);
    Button(setup, "listen", N_("Listen"), [] {
        Require_Session();
        windows.session->Listen(Number(Text(windows.port), 65535));
        Set_Text(windows.status, _("Listening for connections"));
    }, 0.44f, 0.02f, 0.20f, 0.08f);
    Button(setup, "enable", N_("Enable / Disable"), [] {
        if (windows.session) {
            windows.session.reset();
            windows.log.clear();
            if (windows.transcript)
                windows.transcript->setText("");
            if (windows.chat)
                windows.chat->hide();
            Set_Text(windows.status, _("Multiplayer disabled"));
        }
        else {
            const auto directory = pResource_Manager->Get_User_Data_Directory();
            windows.session = std::make_unique<Network::Session>(
                std::filesystem::u8path(path_to_utf8(directory / "multiplayer-identity.pem")));
            Set_Text(windows.status, _("Multiplayer enabled"));
        }
    }, 0.66f, 0.02f, 0.32f, 0.08f);
    windows.captions.emplace_back(Child(setup, "TSCLook256/Label", "address_label", 0.02f, 0.12f, 0.25f, 0.08f), N_("Peer IPv4 / IPv6"));
    windows.address = Entry(setup, "address", "", 0.28f, 0.12f, 0.35f, 0.08f, 64);
    windows.remote_port = Port_Entry(setup, "peer_port", 0.64f, 0.12f, 0.13f);
    Button(setup, "connect", N_("Connect"), [] {
        Require_Session();
        windows.session->Connect(Text(windows.address), Number(Text(windows.remote_port), 65535));
        Set_Text(windows.status, _("Connecting"));
    }, 0.78f, 0.12f, 0.20f, 0.08f);
    windows.status = Child(setup, "TSCLook256/Label", "status", 0.02f, 0.22f, 0.96f, 0.08f);
    Set_Text(windows.status, _("Multiplayer disabled"));
    windows.roster = static_cast<CEGUI::MultiLineEditbox*>(Child(setup, "TSCLook256/MultiLineEditbox",
        "roster", 0.02f, 0.32f, 0.96f, 0.51f));
    windows.roster->setReadOnly(true);
    windows.roster->setWordWrapping(true);
    windows.captions.emplace_back(Child(setup, "TSCLook256/Label", "id_label", 0.02f, 0.86f, 0.18f, 0.10f), N_("Peer ID"));
    windows.peer_id = Entry(setup, "peer_id", "", 0.21f, 0.86f, 0.11f, 0.10f, 10);
    Button(setup, "approve", N_("Approve"), [] {
        Require_Session();
        windows.session->Approve(Number(Text(windows.peer_id), 0xffffffffu));
    }, 0.34f, 0.86f, 0.20f, 0.10f);
    Button(setup, "disconnect", N_("Disconnect"), [] {
        Require_Session();
        windows.session->Disconnect(Number(Text(windows.peer_id), 0xffffffffu));
    }, 0.55f, 0.86f, 0.21f, 0.10f);
    Button(setup, "chat", N_("Chat"), [] {
        Require_Session();
        Toggle_Network_Chat();
    }, 0.78f, 0.86f, 0.20f, 0.10f);
}

std::string Roster()
{
    if (!windows.session)
        return {};
    std::string roster = std::string(_("Your SHA-256 fingerprint")) + "\n" + windows.session->Fingerprint() +
        "\n\n" + _("Compare fingerprints before approving each connection.") + "\n";
    for (const auto& peer : windows.session->Peers()) {
        roster += "\n#" + std::to_string(peer.id) + "  " + peer.address + "  ";
        roster += peer.ready ? _("Connected") : peer.approved ? _("Waiting for peer") : _("Awaiting approval");
        roster += "\n" + peer.fingerprint + "\n";
        for (const auto& identity : peer.roster)
            roster += "  ↳ " + identity + "\n";
    }
    return roster;
}
}

void Show_Network_Setup()
{
    if (!windows.setup)
        Create_Setup();
    Show(windows.setup);
}

bool Toggle_Network_Chat()
{
    if (!windows.session || Get_Level_Replay().Enabled())
        return false;
    if (!windows.chat)
        Create_Chat();
    if (windows.chat->isVisible()) {
        windows.chat->hide();
        windows.chat->deactivate();
    }
    else {
        Show(windows.chat);
        windows.message->activate();
    }
    return true;
}

bool Network_Text_Focused()
{
    const auto focused = [](CEGUI::Editbox* edit) { return edit && edit->isVisible() && edit->isActive(); };
    return focused(windows.message) || focused(windows.target) || focused(windows.port) ||
        focused(windows.address) || focused(windows.remote_port) || focused(windows.peer_id);
}

void Update_Network()
{
    if (Get_Level_Replay().Enabled()) {
        if (windows.setup)
            windows.setup->hide();
        if (windows.chat)
            windows.chat->hide();
        if (windows.session) {
            windows.session.reset();
            windows.log.clear();
            Set_Text(windows.status, _("Multiplayer disabled"));
            if (windows.transcript)
                windows.transcript->setText("");
        }
        return;
    }
    if (windows.roster && windows.setup->isVisible())
        Set_Text(windows.roster, Roster());
    if (!windows.session)
        return;
    windows.session->Tick();
    for (const auto& message : windows.session->Take_Chat())
        Add_Chat("#" + std::to_string(message.peer) +
            (message.private_message ? std::string(" (") + _("Private") + ")" : "") + ": " + message.text);
    for (const auto& error : windows.session->Take_Errors()) {
        Set_Text(windows.status, error);
        Add_Chat(error);
    }

    const auto now = Clock::now();
    if (now < windows.next_publish)
        return;
    windows.next_publish = now + std::chrono::milliseconds(80);
    auto* level = Game_Mode == MODE_LEVEL && !editor_enabled && pActive_Level && pActive_Level->Is_Loaded()
        ? pActive_Level : nullptr;
    if (windows.level != level) {
        windows.level = level;
        windows.level_hash = level ? Network::Level_Identity(level->Get_Authored_Source()) : "-";
    }

    std::vector<Network::Actor> actors;
    if (level && !level->Get_Authored_Source().empty()) {
        const auto add = [&](const LevelPlayer* player, unsigned int slot) {
            if (player && player->m_active && player->m_alex_type != ALEX_DEAD)
                actors.push_back({slot, player->m_pos_x, player->m_pos_y, player->m_direction == DIR_LEFT});
        };
        add(pLevel_Player, 0);
        add(level->Get_Sprite_Manager()->Get_Local_Partner(), 1);
    }
    windows.session->Publish(windows.level_hash.empty() ? "-" : windows.level_hash, actors);
}

void Draw_Network_Players()
{
    if (!windows.session || Get_Level_Replay().Enabled() || editor_enabled ||
        Game_Mode != MODE_LEVEL || !pActive_Level || windows.level != pActive_Level ||
        pActive_Level->Get_Authored_Source().empty())
        return;
    // Reserve two colours per connection, even when one actor is offscreen.
    // Recycle disconnected peers' slots without changing the others.
    const auto peers = windows.session->Peers();
    auto& owners = windows.colour_owners;
    for (auto& id : owners) {
        if (id && std::none_of(peers.begin(), peers.end(), [id](const auto& peer) { return peer.id == id; }))
            id = 0;
    }
    for (const auto& peer : peers) {
        if (!peer.ready || peer.level != windows.level_hash)
            continue;
        auto owner = std::find(owners.begin(), owners.end(), peer.id);
        if (owner == owners.end()) {
            owner = std::find(owners.begin(), owners.end(), 0u);
            if (owner == owners.end())
                continue;
            *owner = peer.id;
        }
        const unsigned int first_colour = 2 + 2 * static_cast<unsigned int>(owner - owners.begin());
        for (const auto& actor : peer.actors) {
            auto* image = pVideo->Get_Surface(actor.left ? "alex/small/stand_left.png" : "alex/small/stand_right.png");
            if (!image)
                continue;
            auto* request = new SurfaceRequest();
            request->m_texture_id = image->m_image;
            request->m_no_camera = false;
            request->m_pos_x = actor.x + image->m_int_x;
            request->m_pos_y = actor.y + image->m_int_y;
            request->m_pos_z = Sprite::m_pos_z_player + 0.00005f;
            request->m_w = image->m_start_w;
            request->m_h = image->m_start_h;
            request->m_alex_palette = first_colour + actor.slot;
            request->m_color.alpha = 195;
            pRenderer->Add(request);
        }
    }
}

void Close_Network()
{
    windows.session.reset();
    if (windows.setup)
        CEGUI::WindowManager::getSingleton().destroyWindow(windows.setup);
    if (windows.chat)
        CEGUI::WindowManager::getSingleton().destroyWindow(windows.chat);
    windows = {};
}
}
