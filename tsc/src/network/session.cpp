#include "session.hpp"

#include <boost/asio.hpp>
#include <boost/asio/ssl.hpp>
#include <openssl/pem.h>
#include <openssl/rand.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <iomanip>
#include <fstream>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <utility>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#else
#include <windows.h>
#endif

#include "config.hpp"
#include "../core/gettext.h"

namespace TSC::Network {
namespace {
namespace asio = boost::asio;
namespace ssl = asio::ssl;
using asio::ip::tcp;
using Error = boost::system::error_code;
constexpr std::size_t max_peers = 8;
constexpr std::size_t max_record = 4096;
constexpr std::size_t max_message = 384;

std::string Hex(const unsigned char* data, unsigned int size)
{
    std::ostringstream result;
    result << std::hex << std::setfill('0');
    for (unsigned int i = 0; i < size; ++i)
        result << std::setw(2) << static_cast<unsigned int>(data[i]);
    return result.str();
}

std::string Fingerprint(X509* cert)
{
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int length = 0;
    if (!cert || X509_digest(cert, EVP_sha256(), hash, &length) != 1)
        throw std::runtime_error(gettext("Cannot read peer certificate fingerprint"));
    return Hex(hash, length);
}

void Write_Identity(const std::filesystem::path& path, const char* data, std::size_t size)
{
#ifdef _WIN32
    const auto file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        throw std::runtime_error(gettext("Cannot create network identity file"));
    DWORD written = 0;
    const bool success = WriteFile(file, data, static_cast<DWORD>(size), &written, nullptr) && written == size;
    CloseHandle(file);
#else
    const int file = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (file < 0)
        throw std::runtime_error(gettext("Cannot create network identity file"));
    const bool success = write(file, data, size) == static_cast<ssize_t>(size);
    close(file);
#endif
    if (!success) {
        std::filesystem::remove(path);
        throw std::runtime_error(gettext("Cannot save network identity"));
    }
}

void Create_Identity(const std::filesystem::path& path)
{
    std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)> generator(EVP_PKEY_CTX_new_id(EVP_PKEY_EC, nullptr), EVP_PKEY_CTX_free);
    EVP_PKEY* raw_key = nullptr;
    if (!generator || EVP_PKEY_keygen_init(generator.get()) != 1 ||
        EVP_PKEY_CTX_set_ec_paramgen_curve_nid(generator.get(), NID_X9_62_prime256v1) != 1 ||
        EVP_PKEY_keygen(generator.get(), &raw_key) != 1)
        throw std::runtime_error(gettext("Cannot generate network identity key"));
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(raw_key, EVP_PKEY_free);
    std::unique_ptr<X509, decltype(&X509_free)> cert(X509_new(), X509_free);
    std::unique_ptr<BIO, decltype(&BIO_free)> output(BIO_new(BIO_s_mem()), BIO_free);
    unsigned char serial[16];
    if (!cert || !output || RAND_bytes(serial, sizeof(serial)) != 1)
        throw std::runtime_error(gettext("Cannot create network certificate"));
    serial[0] &= 0x7f;
    std::unique_ptr<BIGNUM, decltype(&BN_free)> number(BN_bin2bn(serial, sizeof(serial), nullptr), BN_free);
    std::unique_ptr<X509_NAME, decltype(&X509_NAME_free)> name(X509_NAME_new(), X509_NAME_free);
    if (!name || !number || !BN_to_ASN1_INTEGER(number.get(), X509_get_serialNumber(cert.get())) ||
        X509_set_version(cert.get(), 2) != 1 ||
        !X509_gmtime_adj(X509_getm_notBefore(cert.get()), 0) ||
        !X509_gmtime_adj(X509_getm_notAfter(cert.get()), 315360000L) ||
        X509_NAME_add_entry_by_txt(name.get(), "CN", MBSTRING_ASC,
            reinterpret_cast<const unsigned char*>("TSC multiplayer"), -1, -1, 0) != 1 ||
        X509_set_subject_name(cert.get(), name.get()) != 1 ||
        X509_set_issuer_name(cert.get(), name.get()) != 1 ||
        X509_set_pubkey(cert.get(), key.get()) != 1 || X509_sign(cert.get(), key.get(), EVP_sha256()) <= 0 ||
        PEM_write_bio_PrivateKey(output.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) != 1 ||
        PEM_write_bio_X509(output.get(), cert.get()) != 1)
        throw std::runtime_error(gettext("Cannot sign network certificate"));
    char* data = nullptr;
    const auto size = BIO_get_mem_data(output.get(), &data);
    Write_Identity(path, data, size);
}

bool Safe_Text(const std::string& text, std::size_t max)
{
    if (text.empty() || text.size() > max)
        return false;
    // Reject ASCII controls and malformed UTF-8 before passing text to the GUI.
    unsigned int remaining = 0, value = 0, minimum = 0;
    for (unsigned char byte : text) {
        if (remaining) {
            if ((byte & 0xc0) != 0x80)
                return false;
            value = (value << 6) | (byte & 0x3f);
            if (--remaining == 0 && (value < minimum || value > 0x10ffff ||
                (value >= 0xd800 && value <= 0xdfff) || (value >= 0x80 && value <= 0x9f)))
                return false;
        }
        else if (byte < 0x20 || byte == 0x7f) {
            return false;
        }
        else if (byte >= 0x80) {
            if (byte >= 0xc2 && byte <= 0xdf) {
                remaining = 1; value = byte & 0x1f; minimum = 0x80;
            }
            else if (byte >= 0xe0 && byte <= 0xef) {
                remaining = 2; value = byte & 0x0f; minimum = 0x800;
            }
            else if (byte >= 0xf0 && byte <= 0xf4) {
                remaining = 3; value = byte & 0x07; minimum = 0x10000;
            }
            else {
                return false;
            }
        }
    }
    return remaining == 0;
}

bool Valid_Level(const std::string& level)
{
    return level == "-" || (level.size() == 64 && level.find_first_not_of("0123456789abcdef") == std::string::npos);
}

bool Valid_Actor(const Actor& actor)
{
    return actor.slot < 2 && std::isfinite(actor.x) && std::isfinite(actor.y) &&
        std::abs(actor.x) <= 10000000 && std::abs(actor.y) <= 10000000;
}

bool At_End(std::istream& line)
{
    return (line >> std::ws).eof();
}

struct Connection {
    Connection(asio::io_context& io, ssl::context& tls, unsigned int id)
        : socket(io, tls), deadline(io), input(max_record)
    {
        peer.id = id;
    }

    ssl::stream<tcp::socket> socket;
    asio::steady_timer deadline;
    asio::streambuf input;
    Peer peer{};
    std::chrono::steady_clock::time_point last_pose{};
    std::deque<std::string> output;
    bool remote_approved = false;
    bool closed = false;
};

using Link = std::shared_ptr<Connection>;
}

struct Session::Impl {
    explicit Impl(const std::filesystem::path& identity)
        : tls(ssl::context::tls), listener(io)
    {
        if (!std::filesystem::exists(identity))
            Create_Identity(identity);
        // Load both PEM records from the same file.
        std::ifstream file(identity, std::ios::binary);
        const std::string pem((std::istreambuf_iterator<char>(file)), {});
        if (SSL_CTX_set_min_proto_version(tls.native_handle(), TLS1_3_VERSION) != 1)
            throw std::runtime_error(gettext("Cannot require TLS 1.3"));
        tls.use_certificate_chain(asio::buffer(pem));
        tls.use_private_key(asio::buffer(pem), ssl::context::pem);
        fingerprint = Network::Fingerprint(SSL_CTX_get0_certificate(tls.native_handle()));
        tls.set_verify_mode(ssl::verify_peer | ssl::verify_fail_if_no_peer_cert);
        // Authentication is completed by explicit fingerprint approval at both ends.
        tls.set_verify_callback([](bool, ssl::verify_context&) { return true; });
    }

    asio::io_context io;
    ssl::context tls;
    tcp::acceptor listener;
    std::vector<Link> links;
    std::vector<Chat> chat;
    std::vector<std::string> errors;
    std::string fingerprint;
    unsigned int next_id = 1;
    unsigned short listening_port = 0;

    void Close(const Link& link, const std::string& reason = {})
    {
        if (link->closed)
            return;
        link->closed = true;
        if (!reason.empty() && errors.size() < 32)
            errors.push_back(link->peer.address + ": " + reason);
        Error ignored;
        link->deadline.cancel();
        link->socket.lowest_layer().close(ignored);
    }

    void Set_Deadline(const Link& link, std::chrono::seconds duration)
    {
        link->deadline.expires_after(duration);
        link->deadline.async_wait([this, link](Error error) {
            if (!error)
                Close(link, gettext("Connection timed out"));
        });
    }

    void Flush(const Link& link)
    {
        asio::async_write(link->socket, asio::buffer(link->output.front()), [this, link](Error error, std::size_t) {
            if (error || link->closed) {
                Close(link);
                return;
            }
            link->output.pop_front();
            if (!link->output.empty())
                Flush(link);
        });
    }

    void Send(const Link& link, std::string data)
    {
        if (link->closed)
            return;
        if (link->output.size() >= 32) {
            Close(link, gettext("Peer is not receiving messages"));
            return;
        }
        const bool idle = link->output.empty();
        link->output.push_back(std::move(data));
        if (idle)
            Flush(link);
    }

    void Update_Ready(const Link& link)
    {
        link->peer.ready = link->peer.approved && link->remote_approved;
        if (link->peer.ready) {
            link->deadline.cancel();
            Send_Rosters();
        }
    }

    void Send_Rosters()
    {
        std::ostringstream line;
        line << "ROSTER";
        for (const auto& peer : links) {
            if (!peer->closed && peer->peer.ready)
                line << ' ' << peer->peer.fingerprint << ' ' << peer->peer.address << ' ' << peer->peer.port;
        }
        line << '\n';
        for (const auto& peer : links) {
            if (peer->peer.ready)
                Send(peer, line.str());
        }
    }

    bool Handle(const Link& link, const std::string& data)
    {
        std::istringstream line(data);
        line.imbue(std::locale::classic());
        std::string command;
        line >> command;
        if (command == "TSC1" && !link->remote_approved) {
            unsigned int port = 0;
            if (!(line >> port) || port > 65535 || !At_End(line))
                return false;
            link->peer.port = port;
            link->remote_approved = true;
            Update_Ready(link);
            return true;
        }
        if (!link->peer.ready)
            return false;
        if (command == "CHAT" || command == "WHISPER") {
            std::string message;
            std::getline(line, message);
            if (message.empty() || message.front() != ' ' || !Safe_Text(message.substr(1), max_message))
                return false;
            if (chat.size() >= 64)
                return false;
            chat.push_back({link->peer.id, command == "WHISPER", message.substr(1)});
            return true;
        }
        if (command == "POSE") {
            std::string level;
            unsigned int count;
            if (!(line >> level >> count) || !Valid_Level(level) || count > 2 || (level == "-" && count))
                return false;
            std::vector<Actor> actors;
            for (unsigned int i = 0; i < count; ++i) {
                Actor actor{};
                if (!(line >> actor.slot >> actor.x >> actor.y >> actor.left) ||
                    !Valid_Actor(actor) || (!actors.empty() && actors.front().slot == actor.slot))
                    return false;
                actors.push_back(actor);
            }
            if (!At_End(line))
                return false;
            link->peer.level = level;
            link->peer.actors = std::move(actors);
            link->last_pose = std::chrono::steady_clock::now();
            return true;
        }
        if (command == "ROSTER") {
            std::vector<std::string> roster;
            for (std::string item, address; line >> item;) {
                unsigned int port;
                Error invalid_address;
                if (roster.size() >= max_peers || item == "-" || !Valid_Level(item) ||
                    !(line >> address >> port) || port > 65535)
                    return false;
                asio::ip::make_address(address, invalid_address);
                if (invalid_address)
                    return false;
                if (item != fingerprint)
                    roster.push_back(address + (port ? "  port " + std::to_string(port) : "") + "\n    " + item);
            }
            link->peer.roster = std::move(roster);
            return true;
        }
        return false;
    }

    void Read(const Link& link)
    {
        asio::async_read_until(link->socket, link->input, '\n', [this, link](Error error, std::size_t) {
            if (error || link->closed) {
                Close(link);
                return;
            }
            std::istream input(&link->input);
            std::string data;
            std::getline(input, data);
            if (!Handle(link, data)) {
                Close(link, gettext("Invalid multiplayer message"));
                return;
            }
            Read(link);
        });
    }

    void Handshake(const Link& link, ssl::stream_base::handshake_type type)
    {
        link->socket.async_handshake(type, [this, link](Error error) {
            if (error || link->closed) {
                Close(link, gettext("TLS handshake failed"));
                return;
            }
            std::unique_ptr<X509, decltype(&X509_free)> cert(SSL_get_peer_certificate(link->socket.native_handle()), X509_free);
            try {
                link->peer.fingerprint = Network::Fingerprint(cert.get());
            }
            catch (const std::exception& failure) {
                Close(link, failure.what());
                return;
            }
            if (link->peer.fingerprint == fingerprint) {
                Close(link, gettext("Peer has the same network identity"));
                return;
            }
            Set_Deadline(link, std::chrono::seconds(90));
            Read(link);
        });
    }

    void Accept()
    {
        listener.async_accept([this](Error error, tcp::socket socket) {
            if (error || !listener.is_open())
                return;
            if (links.size() < max_peers) {
                Error endpoint_error;
                const auto remote = socket.remote_endpoint(endpoint_error);
                if (!endpoint_error) {
                    auto link = std::make_shared<Connection>(io, tls, next_id++);
                    link->peer.address = remote.address().to_string();
                    link->socket.next_layer() = std::move(socket);
                    links.push_back(link);
                    Set_Deadline(link, std::chrono::seconds(10));
                    Handshake(link, ssl::stream_base::server);
                }
            }
            Accept();
        });
    }
};

Session::Session(const std::filesystem::path& identity) : m_impl(std::make_unique<Impl>(identity)) {}
Session::~Session() = default;

unsigned short Session::Listen(unsigned short port)
{
    auto& acceptor = m_impl->listener;
    if (acceptor.is_open())
        throw std::invalid_argument(gettext("Invalid port or already listening"));
    try {
        Error error;
        auto protocol = tcp::v6();
        acceptor.open(protocol, error);
        if (!error)
            acceptor.set_option(asio::ip::v6_only(false), error);
        if (error) {
            acceptor.close(error);
            protocol = tcp::v4();
            acceptor.open(protocol);
        }
        acceptor.bind(tcp::endpoint(protocol, port));
        acceptor.listen();
        m_impl->listening_port = acceptor.local_endpoint().port();
        m_impl->Accept();
        return m_impl->listening_port;
    }
    catch (...) {
        Error ignored;
        acceptor.close(ignored);
        throw;
    }
}

void Session::Connect(const std::string& address, unsigned short port)
{
    auto& network = *m_impl;
    if (!port || network.links.size() >= max_peers)
        throw std::invalid_argument(gettext("Invalid port or too many peers"));
    const auto endpoint = tcp::endpoint(asio::ip::make_address(address), port);
    auto link = std::make_shared<Connection>(network.io, network.tls, network.next_id++);
    link->peer.address = address;
    network.links.push_back(link);
    network.Set_Deadline(link, std::chrono::seconds(10));
    auto* owner = &network;
    link->socket.next_layer().async_connect(endpoint, [owner, link](Error error) {
        if (error || link->closed) {
            owner->Close(link, error.message());
            return;
        }
        owner->Handshake(link, ssl::stream_base::client);
    });
}

void Session::Tick()
{
    auto& network = *m_impl;
    network.io.restart();
    for (int i = 0; i < 32 && network.io.poll_one(); ++i) {}
    const auto end = std::remove_if(network.links.begin(), network.links.end(), [](const Link& link) { return link->closed; });
    if (end != network.links.end()) {
        network.links.erase(end, network.links.end());
        network.Send_Rosters();
    }
}

void Session::Approve(unsigned int id)
{
    for (const auto& link : m_impl->links) {
        if (link->peer.id == id && !link->peer.fingerprint.empty() && !link->peer.approved && !link->closed) {
            link->peer.approved = true;
            m_impl->Send(link, "TSC1 " + std::to_string(m_impl->listening_port) + "\n");
            m_impl->Update_Ready(link);
        }
    }
}

void Session::Disconnect(unsigned int id)
{
    for (const auto& link : m_impl->links) {
        if (link->peer.id == id)
            m_impl->Close(link);
    }
}

const std::string& Session::Fingerprint() const { return m_impl->fingerprint; }

std::vector<Peer> Session::Peers() const
{
    std::vector<Peer> result;
    for (const auto& link : m_impl->links) {
        if (!link->closed) {
            result.push_back(link->peer);
            if (std::chrono::steady_clock::now() - link->last_pose > std::chrono::seconds(3))
                result.back().actors.clear();
        }
    }
    return result;
}

std::vector<Chat> Session::Take_Chat() { return std::exchange(m_impl->chat, {}); }
std::vector<std::string> Session::Take_Errors() { return std::exchange(m_impl->errors, {}); }

void Session::Publish(const std::string& level, const std::vector<Actor>& actors)
{
    if (!Valid_Level(level) || actors.size() > 2 || (level == "-" && !actors.empty()) ||
        !std::all_of(actors.begin(), actors.end(), Valid_Actor))
        return;
    std::ostringstream line;
    line.imbue(std::locale::classic());
    line << "POSE " << level << ' ' << actors.size();
    for (const auto& actor : actors)
        line << ' ' << actor.slot << ' ' << actor.x << ' ' << actor.y << ' ' << actor.left;
    line << '\n';
    for (const auto& link : m_impl->links) {
        if (link->peer.ready)
            m_impl->Send(link, line.str());
    }
}

void Session::Send_Chat(unsigned int id, const std::string& message)
{
    if (!Safe_Text(message, max_message))
        throw std::invalid_argument(gettext("Enter 1 to 384 bytes of chat text"));
    for (const auto& link : m_impl->links) {
        if (link->peer.ready && (!id || link->peer.id == id))
            m_impl->Send(link, (id ? "WHISPER " : "CHAT ") + message + "\n");
    }
}

std::string Level_Identity(const std::string& source)
{
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int length = 0;
    if (EVP_Digest(source.data(), source.size(), hash, &length, EVP_sha256(), nullptr) != 1)
        throw std::runtime_error(gettext("Cannot identify the active level"));
    return Hex(hash, length);
}

}
