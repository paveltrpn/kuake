module;

export module client : inputhandling;

import console;

import : input;
import : keys;
import : client;

namespace tire {

auto KuakeClient::eventWithKeycode( tire::KeyCode key, bool down, int keycode ) -> void {
    // NOTE: On key press.
    if ( down ) {
        // The backtick key always toggles the console page and flips the input
        // target tracked by the Input interface. It is never typed.
        if ( key == tire::KeyCode{ '`' } ) {
            const auto page = _console->toggleConsolePage();
            switchInputTarget( page );
            return;
        }

        // Console input mode: all input goes into the console input string.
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
                _console->consoleAddChar( static_cast<char>( key ) );
            }

            return;
        }

        // Game input mode: page navigation only, console string untouched.
        if ( key == tire::KeyCode{ '[' } ) {
            const auto page = _console->prevPage();
            switchInputTarget( page );
            return;
        }

        if ( key == tire::KeyCode{ ']' } ) {
            const auto page = _console->nextPage();
            switchInputTarget( page );
            return;
        }

        if ( _inputTarget == InputTarget::GAME ) {
            _events.push( InputEventSct{ ._type = InputEventType::KEY, ._key = key, ._down = down } );
        }
    }

    // NOTE: On key release.
    if ( !down ) {
    }
}

auto KuakeClient::mouseMotion( int dx, int dy ) -> void {
    //
    _events.push( InputEventSct{
        ._type = InputEventType::MOUSE_MOTION, ._dx = static_cast<float>( dx ), ._dy = static_cast<float>( dy ) } );
}

auto KuakeClient::sendKeyEvents() -> void {
    //
}

}  // namespace tire
