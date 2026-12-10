module;

export module client : inputhandling;

import console;

import : input;
import : keys;
import : client;

namespace tire {

auto shiftConsoleCharacter( char key ) -> char {
    if ( ( key >= 'a' ) && ( key <= 'z' ) ) {
        return static_cast<char>( key - 'a' + 'A' );
    }

    switch ( key ) {
        case '`': {
            return '~';
        }
        case '1': {
            return '!';
        }
        case '2': {
            return '@';
        }
        case '3': {
            return '#';
        }
        case '4': {
            return '$';
        }
        case '5': {
            return '%';
        }
        case '6': {
            return '^';
        }
        case '7': {
            return '&';
        }
        case '8': {
            return '*';
        }
        case '9': {
            return '(';
        }
        case '0': {
            return ')';
        }
        case '-': {
            return '_';
        }
        case '=': {
            return '+';
        }
        case '[': {
            return '{';
        }
        case ']': {
            return '}';
        }
        case '\\': {
            return '|';
        }
        case ';': {
            return ':';
        }
        case '\'': {
            return '"';
        }
        case ',': {
            return '<';
        }
        case '.': {
            return '>';
        }
        case '/': {
            return '?';
        }
        default: {
            return key;
        }
    }
}

auto KuakeClient::eventWithKeycode( tire::KeyCode key, bool down, int keycode ) -> void {
    if ( !updateKeyState( key, down ) ) {
        return;
    }

    // NOTE: On key press.
    if ( down ) {
        if ( down && ( key == tire::KeyCode{ '`' } ) && isKeyDown( tire::KeyCode::CTRL ) ) {
            const auto page = _console->toggleConsolePage();
            switchInputTarget( page );
            return;
        }

        // Console input mode.
        if ( _inputTarget == InputTarget::CONSOLE ) {
            if ( key == tire::KeyCode::ENTER ) {
                _console->consoleSubmitLine();
                return;
            }

            if ( key == tire::KeyCode::BACKSPACE ) {
                _console->consoleBackspace();
                return;
            }

            // Printable ascii range: letters, digits, punctuation and space.
            if ( ( key >= tire::KeyCode{ 32 } ) && ( key <= tire::KeyCode{ 126 } ) ) {
                if ( isKeyDown( tire::KeyCode::CTRL ) ) {
                    return;
                }

                auto character = static_cast<char>( key );
                if ( isKeyDown( tire::KeyCode::SHIFT ) ) {
                    character = shiftConsoleCharacter( character );
                }

                _console->consoleAddChar( character );
            }

            return;
        }

        // Game input mode.
        if ( _inputTarget == InputTarget::GAME ) {
            if ( ( key == tire::KeyCode{ '[' } ) && isKeyDown( tire::KeyCode::CTRL ) ) {
                const auto page = _console->prevPage();
                switchInputTarget( page );
                return;
            }

            if ( ( key == tire::KeyCode{ ']' } ) && isKeyDown( tire::KeyCode::CTRL ) ) {
                const auto page = _console->nextPage();
                switchInputTarget( page );
                return;
            }
        }
    }

    // Presses and releases both reach the movement key
    // queue, otherwise a key latches down forever. Keys consumed above
    // returned early.
    if ( _inputTarget == InputTarget::GAME ) {
        _events.push( InputEventSct{ //
                                     ._type = InputEventType::KEY,
                                     ._key = key,
                                     ._down = down } );
    }
}

auto KuakeClient::mouseMotion( int dx, int dy ) -> void {
    // Mouse look only feeds the view while the game owns the input target.
    if ( _inputTarget == InputTarget::GAME ) {
        _events.push( InputEventSct{ //
                                     ._type = InputEventType::MOUSE_MOTION,
                                     ._dx = static_cast<float>( dx ),
                                     ._dy = static_cast<float>( dy ) } );
    }
}

}  // namespace tire
