// Domain: ai-lesson
#include "connection.hpp"
#include "input_limits.hpp"

namespace odeum::lesson {
namespace beast = boost::beast;
namespace http = beast::http;

Connection::Connection(boost::asio::ip::tcp::socket socket, Server& server, bool console, std::shared_ptr<std::atomic<std::size_t>> connections)
    : ws_(std::move(socket)), server_(server), console_(console), connections_(std::move(connections)) {
    beast::error_code error;
    const auto peer = beast::get_lowest_layer(ws_).socket().remote_endpoint(error);
    peer_loopback_ = !error && peer.address().is_loopback();
}
Connection::~Connection() { --*connections_; }
void Connection::start() {
    parser_.body_limit(max_request_body_bytes); parser_.header_limit(max_request_header_bytes);
    beast::get_lowest_layer(ws_).expires_after(std::chrono::seconds(10));
    http::async_read(ws_.next_layer(), buffer_, parser_, [self = shared_from_this()](beast::error_code error, std::size_t) {
        if (error) { self->close(); return; }
        self->route();
    });
}
void Connection::close() {
    if (closed_) return;
    closed_ = true;
    beast::error_code ignored;
    beast::get_lowest_layer(ws_).socket().shutdown(boost::asio::ip::tcp::socket::shutdown_both, ignored);
    beast::get_lowest_layer(ws_).socket().close(ignored);
    if (!joined_) return;
    joined_ = false;
    if (console_) server_.console_leave(this); else server_.leave(class_, student_, this);
}
}
