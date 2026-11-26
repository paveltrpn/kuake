module;

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module transport : handshake;

import : msgcodec;

namespace tire {

// Ironwail-style control handshake shared by the kc client and the ks server:
// the client sends [CCREQ_CONNECT]["QUAKE" + NUL][version], the server answers
// with either [CCREP_ACCEPT] or [CCREP_REJECT][reason + NUL].
//
// Deviations from ironwail: no 8-byte ctl header (TcpFrameCodec already
// length-prefixes every TCP frame, and keepalive frames carry no header
// either), no port field in CCREP_ACCEPT (a single TCP connection has no port
// switch), and the version byte is NET_PROTOCOL_VERSION (transport protocol),
// not the game protocol 15 / 666 / 999.

export constexpr auto kHandshakeMagic = std::string_view{ "QUAKE" };

export constexpr auto kHandshakeProtocolVersion = uint8_t{ 3 };

export constexpr auto kHandshakeVersionMismatchReason = std::string_view{ "Incompatible version." };

export enum class HandshakeRequest : uint8_t {
    //
    CONNECT = 0x01
};

export enum class HandshakeReply : uint8_t {
    //
    ACCEPT = 0x81,
    REJECT = 0x82
};

export struct HandshakeReplyData {
    HandshakeReply _type{ HandshakeReply::REJECT };
    std::string _reason{};
};

// Builds the CCREQ_CONNECT payload: [type]["QUAKE" + NUL][protocol version].
export auto handshakeRequestPayload() -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( 1 + kHandshakeMagic.size() + 1 + 1 );

    payload.push_back( static_cast<std::byte>( HandshakeRequest::CONNECT ) );
    msgcodec::writeString( payload, kHandshakeMagic );
    payload.push_back( static_cast<std::byte>( kHandshakeProtocolVersion ) );

    return payload;
}

// Parses a CCREQ_CONNECT payload: validates the type byte and the magic
// string, returns the requested protocol version.
export auto parseHandshakeRequest( std::span<const std::byte> payload ) -> std::expected<uint8_t, ParseError> {
    if ( payload.empty() ) {
        return std::unexpected( ParseError::InsufficientData );
    }

    const auto type = static_cast<HandshakeRequest>( std::to_integer<uint8_t>( payload.front() ) );

    if ( type != HandshakeRequest::CONNECT ) {
        return std::unexpected( ParseError::InvalidMessageType );
    }

    const auto magic = msgcodec::readString( payload, 1 );

    if ( !magic ) {
        return std::unexpected( magic.error() );
    }

    if ( *magic != kHandshakeMagic ) {
        return std::unexpected( ParseError::MalformedPayload );
    }

    return msgcodec::readUint8( payload, 1 + kHandshakeMagic.size() + 1 );
}

// Builds the CCREP_ACCEPT payload: [type] only.
export auto handshakeAcceptPayload() -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( 1 );

    payload.push_back( static_cast<std::byte>( HandshakeReply::ACCEPT ) );

    return payload;
}

// Builds the CCREP_REJECT payload: [type][reason + NUL].
export auto handshakeRejectPayload( std::string_view reason ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( 1 + reason.size() + 1 );

    payload.push_back( static_cast<std::byte>( HandshakeReply::REJECT ) );
    msgcodec::writeString( payload, reason );

    return payload;
}

// Parses a CCREP_ACCEPT / CCREP_REJECT payload; a reject carries the reason
// string, an accept carries nothing (no port, see the deviation note above).
export auto parseHandshakeReply( std::span<const std::byte> payload ) -> std::expected<HandshakeReplyData, ParseError> {
    if ( payload.empty() ) {
        return std::unexpected( ParseError::InsufficientData );
    }

    const auto type = static_cast<HandshakeReply>( std::to_integer<uint8_t>( payload.front() ) );

    if ( type != HandshakeReply::ACCEPT && type != HandshakeReply::REJECT ) {
        return std::unexpected( ParseError::InvalidMessageType );
    }

    auto reply = HandshakeReplyData{};
    reply._type = type;

    if ( type == HandshakeReply::REJECT ) {
        const auto reason = msgcodec::readString( payload, 1 );

        if ( !reason ) {
            return std::unexpected( reason.error() );
        }

        reply._reason = *reason;
    }

    return reply;
}

}  // namespace tire
