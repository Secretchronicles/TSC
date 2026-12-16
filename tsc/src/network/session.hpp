#ifndef TSC_NETWORK_SESSION_HPP
#define TSC_NETWORK_SESSION_HPP

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace TSC::Network {

inline constexpr std::size_t max_peers = 8;

struct Actor {
    unsigned int slot;
    float x, y;
    bool left;
};

struct Peer {
    unsigned int id;
    std::string address, fingerprint, level;
    unsigned short port = 0;
    bool approved = false, ready = false;
    std::vector<Actor> actors;
    std::vector<std::string> roster;
};

struct Chat {
    unsigned int peer;
    bool private_message;
    std::string text;
};

class Session {
public:
    explicit Session(const std::filesystem::path& identity);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    unsigned short Listen(unsigned short port);
    void Connect(const std::string& numeric_address, unsigned short port);
    void Tick();
    void Approve(unsigned int peer);
    void Disconnect(unsigned int peer);
    const std::string& Fingerprint() const;
    std::vector<Peer> Peers() const;
    std::vector<Chat> Take_Chat();
    std::vector<std::string> Take_Errors();
    void Publish(const std::string& level, const std::vector<Actor>& actors);
    void Send_Chat(unsigned int peer, const std::string& message);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

std::string Level_Identity(const std::string& source);

}
#endif
