module;

export module input : input;

import : listener;

namespace tire {

export struct Input final {
    Input( InputListener* listener )
        : _listener{ listener } {
        //
    }

    auto eventWithKeycode( int key, bool down, int keycode ) -> void {
        if ( down ) {
            _listener->onKeyboardPress( key );
        }

        if ( !down ) {
        }
    }

    auto mouseMotion( int dx, int dy ) -> void {
        //
    }

private:
    InputListener* _listener{};
};

}  // namespace tire
