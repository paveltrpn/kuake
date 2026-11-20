module;

export module input : listener;

namespace tire {

export struct InputListener {
    virtual auto onKeyboardPress( int key ) -> void = 0;
    virtual auto onMouseMove() -> void = 0;

    virtual ~InputListener() = default;

private:
};

}  // namespace tire