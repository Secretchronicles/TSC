#include "session.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

using TSC::Network::Peer;
using TSC::Network::Session;
using namespace std::chrono_literals;

namespace {
void Check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

template<class Predicate>
void Wait(const std::vector<Session*>& sessions, Predicate done)
{
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < deadline) {
        for (auto* session : sessions)
            session->Tick();
        if (done())
            return;
        std::this_thread::sleep_for(2ms);
    }
    for (auto* session : sessions) {
        for (const auto& error : session->Take_Errors())
            std::cerr << error << '\n';
    }
    throw std::runtime_error("Network condition timed out");
}
}

int main(int argc, char** argv)
{
    Check(argc == 2, "Pass an empty scratch directory");
    const auto directory = std::filesystem::path(argv[1]);
    const auto host_identity = directory / "host.pem";
    Session host(host_identity);
    Session ipv4(directory / "ipv4.pem");
    Session ipv6(directory / "ipv6.pem");
    const std::vector<Session*> sessions{&host, &ipv4, &ipv6};
    Check(Session(host_identity).Fingerprint() == host.Fingerprint(), "Identity changed when reopened");
#ifndef _WIN32
    using Permissions = std::filesystem::perms;
    Check((std::filesystem::status(host_identity).permissions() &
        (Permissions::group_all | Permissions::others_all)) == Permissions::none, "Private key is readable by others");
#endif
    const auto port = host.Listen(0);
    const auto other_port = ipv6.Listen(0);
    ipv4.Connect("127.0.0.1", port);
    ipv6.Connect("::1", port);
    Wait(sessions, [&] {
        auto peers = host.Peers();
        return peers.size() == 2 && !ipv4.Peers().empty() && !ipv6.Peers().empty() &&
            !ipv4.Peers().front().fingerprint.empty() && !ipv6.Peers().front().fingerprint.empty() &&
            std::all_of(peers.begin(), peers.end(), [](const Peer& peer) { return !peer.fingerprint.empty(); });
    });
    unsigned int host_v4 = 0, host_v6 = 0;
    for (const auto& peer : host.Peers()) {
        Check(!peer.ready, "Unapproved connection became ready");
        if (peer.fingerprint == ipv4.Fingerprint())
            host_v4 = peer.id;
        if (peer.fingerprint == ipv6.Fingerprint())
            host_v6 = peer.id;
        host.Approve(peer.id);
    }
    Check(host_v4 && host_v6, "Peer fingerprints are incorrect");
    Check(ipv4.Peers().front().fingerprint == host.Fingerprint(), "Wrong server fingerprint");
    for (auto* session : sessions)
        session->Tick();
    host.Send_Chat(0, "Early message");
    Check(!host.Peers().front().ready, "One-sided approval gave access");
    ipv4.Approve(ipv4.Peers().front().id);
    ipv6.Approve(ipv6.Peers().front().id);
    Wait(sessions, [&] {
        const auto peers = ipv4.Peers();
        return peers.front().ready && peers.front().roster.size() == 1 && !ipv6.Peers().front().roster.empty();
    });
    Check(ipv4.Peers().front().roster.front().find(std::to_string(other_port)) != std::string::npos, "LAN roster lost peer port");

    host.Send_Chat(host_v4, "Privé");
    host.Send_Chat(0, "Everyone");
    unsigned int delivered_v4 = 0, delivered_v6 = 0;
    Wait(sessions, [&] {
        for (const auto& chat : ipv4.Take_Chat()) {
            Check(chat.text == (delivered_v4 == 0 ? "Privé" : "Everyone") &&
                chat.private_message == (delivered_v4 == 0), "Chat text, recipient, or order changed");
            ++delivered_v4;
        }
        for (const auto& chat : ipv6.Take_Chat()) {
            Check(chat.text == "Everyone" && !chat.private_message, "Private or unapproved chat leaked");
            ++delivered_v6;
        }
        return delivered_v4 == 2 && delivered_v6 == 1;
    });
    try {
        host.Send_Chat(0, "bad\nmessage");
        throw std::runtime_error("Control character was accepted");
    }
    catch (const std::invalid_argument&) {}

    const auto arena = TSC::Network::Level_Identity("identical authored level");
    const auto other = TSC::Network::Level_Identity("a different version of the level");
    Check(arena != other, "Level identity ignores authored content");
    ipv4.Publish(arena, {{0, 180.25f, -300.5f, false}});
    ipv6.Publish(arena, {{0, 100, -90, true}, {1, 200, -30, false}});
    Wait(sessions, [&] {
        const auto peers = host.Peers();
        return std::all_of(peers.begin(), peers.end(), [&](const Peer& p) {
            return p.level == arena && p.actors.size() == (p.id == host_v4 ? 1 : 2);
        });
    });
    for (const auto& peer : host.Peers()) {
        if (peer.id == host_v4)
            Check(peer.actors.front().x == 180.25f && peer.actors.front().y == -300.5f, "Solo pose changed");
        else
            Check(peer.actors[1].slot == 1 && peer.actors[0].left, "Co-op pose changed");
    }
    ipv6.Publish("-", {});
    Wait(sessions, [&] {
        const auto peers = host.Peers();
        return std::any_of(peers.begin(), peers.end(), [](const Peer& p) { return p.level == "-" && p.actors.empty(); });
    });
    host.Disconnect(host_v6);
    Wait(sessions, [&] { return host.Peers().size() == 1 && ipv6.Peers().empty() && ipv4.Peers().front().roster.empty(); });
    std::cout << "Encrypted IPv4 and IPv6 sessions, identity approval, rosters, chat, and player poses passed.\n";
}
