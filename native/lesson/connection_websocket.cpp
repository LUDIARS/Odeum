// Domain: ai-lesson
#include "connection.hpp"
#include "input_limits.hpp"
#include <boost/asio/post.hpp>

namespace odeum::lesson {
namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;
namespace {
constexpr unsigned max_messages_per_second = 120;   // same ceiling as the relay
constexpr std::size_t max_queued_messages = 256, max_queued_bytes = 512 * 1024;
// Snapshots and timelines for a full class exceed the 16 KiB cap that applies to what clients send.
constexpr std::size_t max_outgoing_bytes = 256 * 1024;

}

void Connection::upgrade(const Request& request, std::function<void()> admit) {
    if (!websocket::is_upgrade(request)) { respond(400, {{"error", "upgrade_required"}}); return; }
    beast::get_lowest_layer(ws_).expires_never();
    auto timeout = websocket::stream_base::timeout::suggested(beast::role_type::server);
    timeout.idle_timeout = std::chrono::seconds(60); timeout.keep_alive_pings = true;
    ws_.set_option(timeout); ws_.read_message_max(message_limits.bytes);
    ws_.async_accept(request, [self = shared_from_this(), admit = std::move(admit)](beast::error_code error) {
        if (error) { self->close(); return; }
        try { admit(); self->read(); }
        catch (const ProtocolError& failure) { self->close_after_write_ = true; self->send(error_message(failure.code, failure.what())); }
        catch (const std::exception&) { self->close(); }
    });
}
void Connection::read() {
    if (closed_) return;
    ws_.async_read(buffer_, [self = shared_from_this()](beast::error_code error, std::size_t) {
        if (error) { self->close(); return; }
        try {
            if (!self->joined_) { self->close(); return; }
            if (!self->ws_.got_text()) throw ProtocolError("invalid_message", "Text frames required");
            const auto now = monotonic_ms();
            if (now - self->window_ >= 1000) { self->window_ = now; self->messages_ = 0; }
            if (++self->messages_ > max_messages_per_second) { self->close(); return; }
            const auto message = parse_client_message(beast::buffers_to_string(self->buffer_.data()));
            if (self->console_) self->class_ = self->server_.from_console(self.get(), self->class_, message);
            else self->server_.from_student(self->class_, self->student_, message);
        } catch (const ProtocolError& failure) { self->send(error_message(failure.code, failure.what())); }
        catch (const std::exception&) { self->send(error_message("invalid_message", "Message rejected")); }
        self->buffer_.consume(self->buffer_.size());
        self->read();
    });
}
void Connection::send(const Json& body) {
    if (closed_) return;
    auto wire = body.dump(-1, ' ', false, Json::error_handler_t::replace);
    if (wire.size() > max_outgoing_bytes || queued_bytes_ + wire.size() > max_queued_bytes || writes_.size() >= max_queued_messages) {
        boost::asio::post(ws_.get_executor(), [self = shared_from_this()] { self->close(); });
        return;
    }
    queued_bytes_ += wire.size();
    writes_.push_back(std::move(wire));
    if (writes_.size() == 1) write();
}
void Connection::finish() {
    if (closed_) return;
    close_after_write_ = true;
    if (writes_.empty()) boost::asio::post(ws_.get_executor(), [self = shared_from_this()] { self->close(); });
}
void Connection::write() {
    if (closed_ || writes_.empty()) return;
    ws_.text(true);
    ws_.async_write(boost::asio::buffer(writes_.front()), [self = shared_from_this()](beast::error_code error, std::size_t) {
        if (error) { self->close(); return; }
        self->queued_bytes_ -= self->writes_.front().size();
        self->writes_.pop_front();
        if (self->writes_.empty() && self->close_after_write_) self->close(); else self->write();
    });
}
}
