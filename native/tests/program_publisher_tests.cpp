// Domain: program-production
// YouTubePublisher against a TLS + RTMP ingest on loopback: a real publish, then a backlog. The
// ingest's certificate is generated here and trusted through SSL_CERT_FILE, which CMake sets.
#include "check.hpp"
#include "core/bytes.hpp"
#include "core/rtmp_publisher.hpp"
#include "transport/youtube_publisher.hpp"
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/asio/write.hpp>
#include <odeum/environment.hpp>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509v3.h>
#include <array>
#include <atomic>
#include <chrono>
#include <thread>

using namespace odeum::program;
using namespace std::chrono_literals;
namespace asio = boost::asio;

namespace {
template<class T, auto Free> struct Deleter { void operator()(T* p) const noexcept { Free(p); } };
template<class T, auto Free> using Owned = std::unique_ptr<T, Deleter<T, Free>>;
using Key = Owned<EVP_PKEY, EVP_PKEY_free>;
using Certificate = Owned<X509, X509_free>;
using File = Owned<BIO, BIO_free_all>;

Certificate certificate(EVP_PKEY* key) {
    Certificate result(X509_new());
    check(result != nullptr, "Certificate");
    X509_set_version(result.get(), 2);
    ASN1_INTEGER_set(X509_get_serialNumber(result.get()), 1);
    X509_gmtime_adj(X509_getm_notBefore(result.get()), -3600);
    X509_gmtime_adj(X509_getm_notAfter(result.get()), 3600);
    X509_set_pubkey(result.get(), key);
    Owned<X509_NAME, X509_NAME_free> name(X509_NAME_new());
    const std::array<unsigned char, 9> host{'l', 'o', 'c', 'a', 'l', 'h', 'o', 's', 't'};
    check(name && X509_NAME_add_entry_by_txt(name.get(), "CN", MBSTRING_ASC, host.data(), static_cast<int>(host.size()), -1, 0) == 1, "Name");
    X509_set_subject_name(result.get(), name.get());
    X509_set_issuer_name(result.get(), name.get());
    Owned<X509_EXTENSION, X509_EXTENSION_free> hosts(X509V3_EXT_conf_nid(nullptr, nullptr, NID_subject_alt_name, "DNS:localhost"));
    check(hosts && X509_add_ext(result.get(), hosts.get(), -1) == 1, "Host name");
    check(X509_sign(result.get(), key, EVP_sha256()) != 0, "Signature");
    return result;
}

std::vector<std::byte> command(const std::vector<Amf0Value>& values, std::uint32_t stream_id = 0) {
    std::vector<std::byte> out;
    ChunkWriter().write(3, {rtmp_type::command_amf0, 0, stream_id, amf0_encode(values)}, out);
    return out;
}

// Accepts one publish, answers its commands and reads what follows until the client leaves.
class Ingest {
public:
    Ingest(EVP_PKEY* key, X509* cert) : tls_(asio::ssl::context::tls_server), acceptor_(io_, {asio::ip::address_v4::loopback(), 0}) {
        check(SSL_CTX_use_certificate(tls_.native_handle(), cert) == 1 && SSL_CTX_use_PrivateKey(tls_.native_handle(), key) == 1, "Server key");
        thread_ = std::thread([this] { try { serve(); } catch (const std::exception&) { /* the client closed the connection: the test reads media_ */ } });
    }
    ~Ingest() {
        // Unblocks an accept nobody answered; a served connection ends when the publisher stops.
        boost::system::error_code ignored;
        asio::ip::tcp::socket wake(io_);
        wake.connect({asio::ip::address_v4::loopback(), port()}, ignored);
        wake.close(ignored);
        thread_.join();
    }
    Ingest(const Ingest&) = delete;
    Ingest& operator=(const Ingest&) = delete;
    unsigned short port() const { return acceptor_.local_endpoint().port(); }
    std::size_t media() const { return media_; }
private:
    void serve() {
        asio::ssl::stream<asio::ip::tcp::socket> stream(acceptor_.accept(), tls_);
        stream.handshake(asio::ssl::stream_base::server);
        std::vector<std::byte> hello(1 + rtmp_handshake_size), echo(rtmp_handshake_size);
        asio::read(stream, asio::buffer(hello));
        std::vector<std::byte> reply(1 + 2 * rtmp_handshake_size);
        reply[0] = std::byte{rtmp_version};
        asio::write(stream, asio::buffer(reply));
        asio::read(stream, asio::buffer(echo));
        ChunkReader reader;
        std::vector<std::byte> buffer(64 * 1024);
        while (true) {
            const auto size = stream.read_some(asio::buffer(buffer));
            for (const auto& message : reader.feed(std::span(buffer).first(size))) {
                if (message.type == rtmp_type::video) ++media_;
                if (message.type != rtmp_type::command_amf0) continue;
                const auto values = amf0_decode(message.payload);
                const auto& name = values.at(0).string;
                if (name == "connect") asio::write(stream, asio::buffer(command({Amf0Value::of("_result"), Amf0Value::of(1.0), Amf0Value::null(), Amf0Value::null()})));
                if (name == "createStream") asio::write(stream, asio::buffer(command({Amf0Value::of("_result"), Amf0Value::of(values.at(1).number), Amf0Value::null(), Amf0Value::of(1.0)})));
                if (name == "publish") asio::write(stream, asio::buffer(command({Amf0Value::of("onStatus"), Amf0Value::of(0.0), Amf0Value::null(),
                    Amf0Value::object({{"code", Amf0Value::of("NetStream.Publish.Start")}})}, 1)));
            }
        }
    }
    asio::io_context io_;
    asio::ssl::context tls_;
    asio::ip::tcp::acceptor acceptor_;
    std::atomic<std::size_t> media_{0};
    std::thread thread_;
};

// An Annex-B keyframe with parameter sets, large enough to pass the queue's limit on its own.
odeum::presenter::EncodedFrame keyframe(std::int64_t us) {
    odeum::presenter::EncodedFrame frame;
    for (const auto& nal : {std::vector<int>{0x67, 0x42, 0xC0, 0x1F, 0xD9}, std::vector<int>{0x68, 0xCE, 0x3C, 0x80}, std::vector<int>{0x65, 0x88}}) {
        for (const int b : {0, 0, 0, 1}) frame.data.push_back(static_cast<std::byte>(b));
        for (const int b : nal) frame.data.push_back(static_cast<std::byte>(b));
    }
    frame.data.resize(frame.data.size() + 4096, std::byte{0x42});
    frame.timestamp_us = frame.decode_timestamp_us = us;
    frame.keyframe = true;
    return frame;
}

template<std::predicate Condition> bool within(std::chrono::seconds limit, Condition condition) {
    const auto deadline = std::chrono::steady_clock::now() + limit;
    while (!condition()) {
        if (std::chrono::steady_clock::now() > deadline) return false;
        std::this_thread::sleep_for(1ms);
    }
    return true;
}

// The ingest's key and certificate, for localhost only, written to the file the client trusts.
struct Identity {
    Key key{EVP_EC_gen("P-256")};
    Certificate certificate;
    Identity() {
        check(key != nullptr, "Key generation");
        certificate = ::certificate(key.get());
        const auto trusted = odeum::environment_value("SSL_CERT_FILE");
        check(trusted.has_value(), "SSL_CERT_FILE names the file to write the certificate to");
        const File file(BIO_new_file(trusted->c_str(), "wb"));
        check(file && PEM_write_bio_X509(file.get(), certificate.get()) == 1, "Certificate file");
    }
};

// The keyframe request of a backlog may call back into the publisher, so it must not run with the
// publisher's lock held (it would wait for itself; CTest's TIMEOUT ends such a run).
void backlog_calls_back(const Identity& identity) {
    odeum::presenter::EventQueue ui;
    std::atomic<int> requests{0};
    std::atomic<std::uint64_t> dropped{0};
    std::string failure;
    bool live = false;
    YouTubePublisher* self = nullptr;
    Ingest ingest(identity.key.get(), identity.certificate.get());
    // 1 kbps: two seconds of it are 250 bytes, so the second queued frame finds a backlog.
    YouTubePublisher publisher(ui, {1280, 720, 30, 1, 0, 48000, 2}, {
        [&live] { live = true; }, [&failure](const std::string& code) { failure = code; },
        [&] { dropped = self->stats().dropped_frames; ++requests; }, {}});
    self = &publisher;
    const RtmpEndpoint endpoint{"localhost", ingest.port(), "live2", "rtmps://localhost/live2"};
    publisher.start(endpoint, "key");
    check(within(20s, [&] { ui.drain(); return live || !failure.empty(); }) && live, "Publish starts");
    check(requests == 1, "A keyframe is asked for when the publish starts");
    std::int64_t us = 0;
    check(within(20s, [&] {
        for (int i = 0; i < 50 && requests < 2; ++i) publisher.video(keyframe(us += 33'000));
        return requests >= 2;
    }), "A backlog asks for a keyframe");
    check(dropped > 0 && publisher.stats().dropped_frames >= dropped, "The callback read the drop count");
    publisher.video(keyframe(us += 33'000));
    check(within(20s, [&] { return ingest.media() > 0; }), "Media reaches the ingest");
    publisher.stop();
}

// The same trusted certificate does not vouch for another host.
void other_host_refused(const Identity& identity) {
    odeum::presenter::EventQueue ui;
    std::string failure;
    bool live = false;
    Ingest ingest(identity.key.get(), identity.certificate.get());
    YouTubePublisher publisher(ui, {1280, 720, 30, 1, 0, 48000, 2}, {
        [&live] { live = true; }, [&failure](const std::string& code) { failure = code; }, {}, {}});
    publisher.start({"127.0.0.1", ingest.port(), "live2", "rtmps://127.0.0.1/live2"}, "key");
    check(within(20s, [&] { ui.drain(); return live || !failure.empty(); }), "The publish ends");
    check(!live && failure == "network", "A certificate for localhost is refused for 127.0.0.1");
}
}

int main() {
    return run([] {
        const Identity identity;
        backlog_calls_back(identity);
        other_host_refused(identity);
    });
}
