module;

#include <string>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <stdexcept>
#include <utility>
#include <optional>
#include <format>

export module config : cfg;

namespace tire {

export struct CfgPos {
    size_t _line{ 1 };
    size_t _col{ 1 };
};

enum class Error : uint8_t {
    UNTERMINATED_STRING,
    UNTERMINATED_COMMENT,
    UNKNOWN_ESCAPE,
    COMMAND_EXPECTED,
    UNEXPECTED_RBRACE,
    UNCLOSED_BLOCK,
};

enum class Kind : uint8_t { WORD, NUMBER, STRING, SEMI, LBRACE, RBRACE, EOL, END_OF_FILE };

struct Token {
    Token() = default;

    Token( const Token& other ) = default;
    Token( Token&& other ) = default;

    auto operator=( const Token& other ) -> Token& = default;
    auto operator=( Token&& other ) -> Token& = default;

    ~Token() = default;

    [[nodiscard]]
    auto text() const -> std::string_view {
        if ( _kind == Kind::STRING ) {
            return _cooked;
        }

        return _raw;
    }

    Kind _kind{};
    std::string_view _raw{};  // source slice (String: without quotes), zero-copy
    std::string _cooked{};    // decoded value (String only)
    CfgPos _pos{};
};

// ============================================================================
// ============== Lexer =======================================================
// ============================================================================

// Streaming tokenizer over cfg source producing zero-copy tokens.
struct Lexer final {
public:
    explicit Lexer( std::string_view source ) noexcept
        : _src{ source } {
        //
    }

    auto next() -> std::expected<Token, Error> {
        auto state{ State::START };
        auto start = _pos;
        auto cooked = std::string{};

        for ( ;; ) {
            const auto c = peek();

            switch ( state ) {
                case State::START: {
                    if ( isSpace( c ) ) {
                        bump();
                        continue;
                    }
                    start = _pos;
                    _tokLine = _line;
                    _tokCol = _col;
                    if ( c == '\0' ) {
                        return emit( Kind::END_OF_FILE, start );
                    }
                    if ( c == '\n' ) {
                        bump();
                        return emit( Kind::EOL, start );
                    }
                    if ( c == ';' ) {
                        bump();
                        return emit( Kind::SEMI, start );
                    }
                    if ( c == '{' ) {
                        bump();
                        return emit( Kind::LBRACE, start );
                    }
                    if ( c == '}' ) {
                        bump();
                        return emit( Kind::RBRACE, start );
                    }
                    if ( c == '"' ) {
                        bump();
                        start = _pos;
                        state = State::STRING;
                        continue;
                    }
                    if ( c == '/' && peek( 1 ) == '/' ) {
                        bump();
                        bump();
                        state = State::LINE_COMMENT;
                        continue;
                    }
                    if ( c == '/' && peek( 1 ) == '*' ) {
                        bump();
                        bump();
                        state = State::BLOCK_COMMENT;
                        continue;
                    }
                    if ( c == '0' && ( peek( 1 ) == 'x' || peek( 1 ) == 'X' ) && isHex( peek( 2 ) ) ) {
                        bump();
                        bump();
                        state = State::HEX;
                        continue;
                    }
                    if ( isDigit( c ) || ( ( c == '-' || c == '+' ) && isDigit( peek( 1 ) ) ) ) {
                        if ( c == '-' || c == '+' ) {
                            bump();
                        }
                        state = State::INT;
                        continue;
                    }
                    state = State::WORD;
                    continue;  // joystick, m_side, +attack, e1m1, ...
                }
                case State::WORD: {
                    const auto commentAhead = c == '/' && ( peek( 1 ) == '/' || peek( 1 ) == '*' );

                    if ( isWordChar( c ) && !commentAhead ) {
                        bump();
                        continue;
                    }
                    return emit( Kind::WORD, start );
                }
                case State::INT: {
                    if ( isDigit( c ) ) {
                        bump();
                        continue;
                    }
                    if ( c == '.' ) {
                        bump();
                        state = State::FRAC;
                        continue;
                    }
                    if ( c == 'e' || c == 'E' ) {
                        bump();
                        state = State::EXP_SIGN;
                        continue;
                    }
                    if ( isWordChar( c ) ) {
                        state = State::WORD;
                        continue;
                    }
                    return emit( Kind::NUMBER, start );
                }
                case State::HEX: {
                    if ( isHex( c ) ) {
                        bump();
                        continue;
                    }
                    if ( isWordChar( c ) ) {
                        state = State::WORD;
                        continue;
                    }
                    return emit( Kind::NUMBER, start );
                }
                case State::FRAC: {
                    if ( isDigit( c ) ) {
                        bump();
                        continue;
                    }
                    if ( c == 'e' || c == 'E' ) {
                        bump();
                        state = State::EXP_SIGN;
                        continue;
                    }
                    if ( isWordChar( c ) ) {
                        state = State::WORD;
                        continue;
                    }
                    return emit( Kind::NUMBER, start );
                }
                case State::EXP_SIGN: {
                    if ( c == '+' || c == '-' ) {
                        bump();
                        state = State::EXP;
                        continue;
                    }
                    if ( isDigit( c ) ) {
                        state = State::EXP;
                        continue;
                    }
                    state = State::WORD;
                    continue;
                }
                case State::EXP: {
                    if ( isDigit( c ) ) {
                        bump();
                        continue;
                    }
                    if ( isWordChar( c ) ) {
                        state = State::WORD;
                        continue;
                    }
                    return emit( Kind::NUMBER, start );
                }
                case State::STRING: {
                    if ( c == '\0' || c == '\n' ) {
                        return std::unexpected( Error::UNTERMINATED_STRING );
                    }
                    if ( c == '"' ) {
                        auto token = emit( Kind::STRING, start, std::move( cooked ) );
                        bump();
                        return token;
                    }
                    if ( c == '\\' ) {
                        bump();
                        state = State::ESCAPE;
                        continue;
                    }
                    cooked.push_back( c );
                    bump();
                    continue;
                }
                case State::ESCAPE: {
                    if ( c == '\0' ) {
                        return std::unexpected( Error::UNTERMINATED_STRING );
                    }
                    switch ( c ) {
                        case '"': {
                            cooked.push_back( '"' );
                            break;
                        }
                        case '\\': {
                            cooked.push_back( '\\' );
                            break;
                        }
                        case 'n': {
                            cooked.push_back( '\n' );
                            break;
                        }
                        case 't': {
                            cooked.push_back( '\t' );
                            break;
                        }
                        case 'r': {
                            cooked.push_back( '\r' );
                            break;
                        }
                        default: {
                            return std::unexpected( Error::UNKNOWN_ESCAPE );
                        }
                    }
                    bump();
                    state = State::STRING;
                    continue;
                }
                case State::LINE_COMMENT: {
                    if ( c == '\n' || c == '\0' ) {
                        state = State::START;
                        continue;
                    }
                    bump();
                    continue;
                }
                case State::BLOCK_COMMENT: {
                    if ( c == '\0' ) {
                        return std::unexpected( Error::UNTERMINATED_COMMENT );
                    }
                    if ( c == '*' && peek( 1 ) == '/' ) {
                        bump();
                        bump();
                        state = State::START;
                        continue;
                    }
                    bump();
                    continue;
                }
            }
        }
    }

    [[nodiscard]]
    auto where() const noexcept -> CfgPos {
        //
        return { _tokLine, _tokCol };
    }

private:
    enum class State : uint8_t {
        START,
        WORD,
        INT,
        HEX,
        FRAC,
        EXP_SIGN,
        EXP,
        STRING,
        ESCAPE,
        LINE_COMMENT,
        BLOCK_COMMENT,
    };

    [[nodiscard]]
    auto peek( size_t off = 0 ) const noexcept -> char {
        if ( _pos + off < _src.size() ) {
            return _src[_pos + off];
        }
        return '\0';
    }

    auto bump() noexcept -> void {
        if ( _src[_pos] == '\n' ) {
            ++_line;
            _col = 1;
        } else {
            ++_col;
        }
        ++_pos;
    }

    static auto isSpace( char c ) noexcept -> bool {
        //
        return c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f';
    }

    static auto isDigit( char c ) noexcept -> bool {
        //
        return c >= '0' && c <= '9';
    }

    static auto isHex( char c ) noexcept -> bool {
        //
        return isDigit( c ) || ( c >= 'a' && c <= 'f' ) || ( c >= 'A' && c <= 'F' );
    }

    static auto isWordChar( char c ) noexcept -> bool {
        //
        return c != '\0' && !isSpace( c ) && c != '\n' && c != '"' && c != ';' && c != '{' && c != '}';
    }

    [[nodiscard]]
    auto emit( Kind kind, size_t start, std::string value = {} ) const -> Token {
        auto token = Token{};

        token._kind = kind;
        token._raw = _src.substr( start, _pos - start );
        token._cooked = std::move( value );
        token._pos = CfgPos{ _tokLine, _tokCol };

        return token;
    }

private:
    std::string_view _src{};
    size_t _pos{ 0 };
    size_t _line{ 1 };
    size_t _col{ 1 };
    size_t _tokLine{ 1 };
    size_t _tokCol{ 1 };
};

export struct CfgCommand {
    std::string _name{};
    std::vector<std::string> _args{};
    std::vector<CfgCommand> _body{};  // contents of the { ... } block
    bool _hasBlock{ false };
    CfgPos _pos{};
};

export using CfgCommandList = std::vector<CfgCommand>;

// ============================================================================
// ============== CfgParser ===================================================
// ============================================================================

// Single-entry pushdown-automaton parser, whole parse in constructor,
// only the constructor throws.
export struct CfgParser final {
public:
    // Single entry point: the whole parse runs in the constructor; only it throws.
    explicit CfgParser( std::string_view source )
        : _lexer{ source } {
        //
        const auto parsed = parse();

        if ( !parsed.has_value() ) {
            throw std::runtime_error{
                std::format( "cfg:{}:{}: {}", _where._line, _where._col, describe( parsed.error() ) ) };
        }

        _config = std::move( _stack.front()._items );
        _stack.clear();
    }

    [[nodiscard]]
    auto commands() const -> CfgCommandList {
        //
        return _config;
    }

private:
    enum class PState : uint8_t {
        //
        BEGIN,
        ARGS,
        ACCEPT
    };  // automaton states

    enum class Sym : uint8_t {
        //
        BOTTOM,
        BLOCK
    };  // stack symbols

    struct Frame {  // stack frame: symbol + semantics
        Sym _sym{};
        CfgCommandList _items{};               // completed commands of this level
        std::optional<CfgCommand> _pending{};  // command being assembled
    };

    [[nodiscard]]
    static auto describe( Error error ) -> std::string_view {
        switch ( error ) {
            case Error::UNTERMINATED_STRING: {
                return "unterminated string";
            }
            case Error::UNTERMINATED_COMMENT: {
                return "unterminated comment /* ... */";
            }
            case Error::UNKNOWN_ESCAPE: {
                return "unknown escape sequence";
            }
            case Error::COMMAND_EXPECTED: {
                return "expected command name";
            }
            case Error::UNEXPECTED_RBRACE: {
                return "unexpected '}'";
            }
            case Error::UNCLOSED_BLOCK: {
                return "unclosed block '{'";
            }
        }
        std::unreachable();
    }

    auto parse() -> std::expected<void, Error> {
        _stack.clear();
        _stack.push_back( Frame{ ._sym{ Sym::BOTTOM } } );
        _state = PState::BEGIN;

        const auto advanced = advance();

        if ( !advanced ) {
            return advanced;
        }

        while ( _state != PState::ACCEPT ) {
            const auto stepped = step();

            if ( !stepped ) {
                return stepped;
            }

            if ( _state == PState::ACCEPT ) {
                break;
            }

            const auto advancedNext = advance();

            if ( !advancedNext ) {
                return advancedNext;
            }
        }

        return {};
    }

    auto advance() -> std::expected<void, Error> {
        auto token = _lexer.next();

        if ( !token ) {
            _where = _lexer.where();
            return std::unexpected( token.error() );
        }

        _current = std::move( *token );
        _where = _current._pos;
        return {};
    }

    // δ(state, token, stack top) transition
    auto step() -> std::expected<void, Error> {
        const auto k = _current._kind;

        switch ( _state ) {
            case PState::BEGIN: {
                switch ( k ) {
                    case Kind::EOL:
                    case Kind::SEMI: {
                        return {};
                    }
                    case Kind::WORD: {
                        top()._pending = CfgCommand{ ._name{ std::string{ _current.text() } }, ._pos{ _current._pos } };
                        _state = PState::ARGS;
                        return {};
                    }
                    case Kind::RBRACE: {
                        if ( top()._sym != Sym::BLOCK ) {
                            return fail( Error::UNEXPECTED_RBRACE );
                        }
                        closeBlock();
                        return {};
                    }
                    case Kind::END_OF_FILE: {
                        if ( top()._sym != Sym::BOTTOM ) {
                            return fail( Error::UNCLOSED_BLOCK );
                        }
                        _state = PState::ACCEPT;
                        return {};
                    }
                    default: {
                        return fail( Error::COMMAND_EXPECTED );
                    }
                }
            }
            case PState::ARGS: {
                switch ( k ) {
                    case Kind::WORD:
                    case Kind::NUMBER:
                    case Kind::STRING: {
                        top()._pending->_args.emplace_back( _current.text() );
                        return {};
                    }
                    case Kind::LBRACE: {
                        _stack.push_back( Frame{ ._sym{ Sym::BLOCK } } );
                        _state = PState::BEGIN;
                        return {};
                    }
                    case Kind::EOL:
                    case Kind::SEMI: {
                        commit();
                        _state = PState::BEGIN;
                        return {};
                    }
                    case Kind::RBRACE: {
                        if ( top()._sym != Sym::BLOCK ) {
                            return fail( Error::UNEXPECTED_RBRACE );
                        }
                        commit();
                        closeBlock();
                        _state = PState::BEGIN;
                        return {};
                    }
                    case Kind::END_OF_FILE: {
                        if ( top()._sym != Sym::BOTTOM ) {
                            return fail( Error::UNCLOSED_BLOCK );
                        }
                        commit();
                        _state = PState::ACCEPT;
                        return {};
                    }
                }
                break;
            }
            case PState::ACCEPT: {
                break;
            }
        }
        std::unreachable();
    }

    auto fail( Error error ) const -> std::expected<void, Error> {
        //
        return std::unexpected( error );
    }

    auto top() -> Frame& {
        //
        return _stack.back();
    }

    auto commit() -> void {
        auto& frame = top();

        if ( frame._pending ) {
            frame._items.push_back( std::move( *frame._pending ) );
            frame._pending.reset();
        }
    }

    auto closeBlock() -> void {
        auto child = std::move( _stack.back() );

        _stack.pop_back();

        auto& parent = top();

        parent._pending->_body = std::move( child._items );
        parent._pending->_hasBlock = true;
        commit();
    }

private:
    Lexer _lexer;
    Token _current{};
    PState _state{ PState::BEGIN };
    std::vector<Frame> _stack{};  // stack
    CfgCommandList _config{};
    CfgPos _where{};
};

}  // namespace tire
