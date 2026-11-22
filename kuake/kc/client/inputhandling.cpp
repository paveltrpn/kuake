module;

export module client : inputhandling;

import console;

import : keys;

import : client;

namespace tire {

auto KuakeClient::eventWithKeycode( tire::KeyCode key, bool down, int keycode ) -> void {
    if ( !down ) {
        return;
    }

    if ( key == tire::KeyCode{ '[' } ) {
        _console->prevPage();
    }
    if ( key == tire::KeyCode{ ']' } ) {
        _console->nextPage();
    }
    if ( key == tire::KeyCode{ '`' } ) {
        _console->toggleConsolePage();
    }
}

auto KuakeClient::mouseMotion( int dx, int dy ) -> void {
    //
}

}  // namespace tire
