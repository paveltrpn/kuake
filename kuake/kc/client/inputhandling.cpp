module;

export module client : inputhandling;

import console;

import : input;
import : keys;
import : client;

namespace tire {

auto KuakeClient::eventWithKeycode( tire::KeyCode key, bool down, int keycode ) -> void {
    if ( !down ) {
        return;
    }

    // The backtick key always toggles the console page and flips the input
    // target tracked by the Input interface. It is never typed.
    if ( key == tire::KeyCode{ '`' } ) {
        _console->toggleConsolePage();
        switchInputTarget( _console->activePage() );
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
        _console->prevPage();
        switchInputTarget( _console->activePage() );
    }

    if ( key == tire::KeyCode{ ']' } ) {
        _console->nextPage();
        switchInputTarget( _console->activePage() );
    }
}

auto KuakeClient::mouseMotion( int dx, int dy ) -> void {
    //
}

}  // namespace tire
